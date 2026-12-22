#include "screen_cast_portal.h"

#include <gio/gunixfdlist.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

constexpr char kBusName[] = "org.freedesktop.portal.Desktop";
constexpr char kObjectPath[] = "/org/freedesktop/portal/desktop";
constexpr char kScreenCast[] = "org.freedesktop.portal.ScreenCast";
constexpr char kRequest[] = "org.freedesktop.portal.Request";
constexpr char kSession[] = "org.freedesktop.portal.Session";

// Values of the ScreenCast interface.
constexpr guint32 kMonitorSource = 1;
constexpr guint32 kWindowSource = 2;
constexpr guint32 kCursorHidden = 1;
constexpr guint32 kCursorEmbedded = 2;
constexpr guint32 kPersistUntilRevoked = 2;
constexpr guint32 kPersistVersion = 4;  // The first version with restore tokens.
constexpr guint32 kResponseSuccess = 0;
constexpr guint32 kResponseCancelled = 1;

using VariantPtr = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;
VariantPtr Own(GVariant* variant) { return VariantPtr(variant, g_variant_unref); }

[[noreturn]] void ThrowCancelled() {
  throw RecorderErrorException(ErrorCode::kSelectionCancelled,
                               "Nothing was selected to be recorded.");
}

[[noreturn]] void ThrowUnavailable(const std::string& message) {
  throw RecorderErrorException(ErrorCode::kCaptureUnavailable, message);
}

// Takes |error|.
[[noreturn]] void ThrowCallFailed(const char* method, GError* error) {
  const bool cancelled = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
  g_dbus_error_strip_remote_error(error);
  const std::string message = std::string("The screen capture portal failed (") + method +
                              "): " + (error ? error->message : "unknown error");
  g_clear_error(&error);
  if (cancelled) ThrowCancelled();
  ThrowUnavailable(message);
}

// Sources and signal subscriptions made while it exists belong to |context|.
class ScopedThreadContext {
 public:
  explicit ScopedThreadContext(GMainContext* context) : context_(context) {
    g_main_context_push_thread_default(context_);
  }
  ~ScopedThreadContext() { g_main_context_pop_thread_default(context_); }
  ScopedThreadContext(const ScopedThreadContext&) = delete;
  ScopedThreadContext& operator=(const ScopedThreadContext&) = delete;

 private:
  GMainContext* context_;
};

// Options of a portal call.
class Options {
 public:
  Options() { g_variant_builder_init(&builder_, G_VARIANT_TYPE_VARDICT); }
  Options& Add(const char* key, guint32 value) { return Add(key, g_variant_new_uint32(value)); }
  Options& Add(const char* key, const std::string& value) {
    return Add(key, g_variant_new_string(value.c_str()));
  }
  // Floating. Can be called once.
  GVariant* Build() { return g_variant_builder_end(&builder_); }

 private:
  Options& Add(const char* key, GVariant* value) {
    g_variant_builder_add(&builder_, "{sv}", key, value);
    return *this;
  }
  GVariantBuilder builder_;
};

std::string NewToken() {
  static std::atomic<unsigned> counter = 0;
  return "dsr_" + std::to_string(getpid()) + "_" + std::to_string(++counter);
}

class PortalSession final : public IScreenCastSession {
 public:
  PortalSession(GDBusConnection* bus, GCancellable* cancellable)
      : bus_(G_DBUS_CONNECTION(g_object_ref(bus))),
        cancellable_(G_CANCELLABLE(g_object_ref(cancellable))),
        context_(g_main_context_new()) {}

  ~PortalSession() override {
    stop_ = true;
    g_main_context_wakeup(context_);
    if (thread_.joinable()) thread_.join();
    if (closed_subscription_) g_dbus_connection_signal_unsubscribe(bus_, closed_subscription_);
    if (portal_watch_) g_bus_unwatch_name(portal_watch_);
    // Without waiting for the reply: a portal that hangs must not block us.
    if (!session_path_.empty() && !closed_) CallWithoutReply(session_path_, kSession, "Close");
    if (fd_ >= 0) close(fd_);
    // Runs what unsubscribing has queued.
    while (g_main_context_iteration(context_, FALSE)) {
    }
    g_main_context_unref(context_);
    g_object_unref(cancellable_);
    g_object_unref(bus_);
  }

  // Opens the dialog and waits for the answer.
  void Negotiate(const ScreenCastRequest& request) {
    const ScopedThreadContext thread_context(context_);
    const Properties portal = ReadProperties();
    // The call above has started the portal if it was not running.
    portal_watch_ =
        g_bus_watch_name_on_connection(bus_, kBusName, G_BUS_NAME_WATCHER_FLAGS_NONE, nullptr,
                                       OnPortalVanished, this, nullptr);
    CreateSession();
    SelectSources(request, portal);
    Start();
    OpenPipeWire();
    thread_ = std::thread([this] {
      while (!stop_) g_main_context_iteration(context_, TRUE);
    });
  }

  int pipewire_fd() const override { return fd_; }
  uint32_t node_id() const override { return node_id_; }
  std::string restore_token() const override { return restore_token_; }

  void SetClosedHandler(ClosedHandler handler) override {
    {
      std::lock_guard lock(mutex_);
      if (!closed_) {
        on_closed_ = std::move(handler);
        return;
      }
    }
    handler();
  }

  bool WaitUntilClosed(std::chrono::milliseconds timeout) override {
    std::unique_lock lock(mutex_);
    return closed_changed_.wait_for(lock, timeout, [this] { return closed_.load(); });
  }

 private:
  struct Properties {
    guint32 version = 0;
    guint32 source_types = 0;
    guint32 cursor_modes = 0;
  };
  struct Response {
    guint32 code;
    VariantPtr results;
  };

  Properties ReadProperties() {
    GError* error = nullptr;
    GVariant* reply = g_dbus_connection_call_sync(
        bus_, kBusName, kObjectPath, "org.freedesktop.DBus.Properties", "GetAll",
        g_variant_new("(s)", kScreenCast), G_VARIANT_TYPE("(a{sv})"), G_DBUS_CALL_FLAGS_NONE, -1,
        cancellable_, &error);
    Properties properties;
    std::string reason;
    if (reply) {
      const VariantPtr owned = Own(reply);
      const VariantPtr map = Own(g_variant_get_child_value(reply, 0));
      g_variant_lookup(map.get(), "version", "u", &properties.version);
      g_variant_lookup(map.get(), "AvailableSourceTypes", "u", &properties.source_types);
      g_variant_lookup(map.get(), "AvailableCursorModes", "u", &properties.cursor_modes);
      if (properties.source_types != 0) return properties;
    } else if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED) ||
               g_error_matches(error, G_IO_ERROR, G_IO_ERROR_TIMED_OUT) ||
               g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NO_REPLY)) {
      ThrowCallFailed("GetAll", error);
    } else {
      g_dbus_error_strip_remote_error(error);
      reason = std::string(" (") + error->message + ")";
      g_error_free(error);
    }
    throw RecorderErrorException(
        ErrorCode::kUnsupportedPlatform,
        "The desktop has no portal for screen capture. Install xdg-desktop-portal and its "
        "backend for this desktop." + reason);
  }

  void CreateSession() {
    // The path is known before the call, so no early "Closed" is missed.
    const std::string token = NewToken();
    const std::string path = ObjectPath("session", token);
    closed_subscription_ =
        g_dbus_connection_signal_subscribe(bus_, kBusName, kSession, "Closed", path.c_str(),
                                           nullptr, G_DBUS_SIGNAL_FLAGS_NONE, OnClosed, this,
                                           nullptr);
    Options options;
    options.Add("session_handle_token", token);
    Call("CreateSession", options,
         [](GVariant* built) { return g_variant_new("(@a{sv})", built); });
    session_path_ = path;
  }

  void SelectSources(const ScreenCastRequest& request, const Properties& portal) {
    const guint32 types = ((request.monitors ? kMonitorSource : 0) |
                           (request.windows ? kWindowSource : 0)) &
                          portal.source_types;
    if (types == 0) {
      throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                                   "The desktop cannot record this kind of source.");
    }
    Options options;
    options.Add("types", types);
    const guint32 cursor = request.show_cursor ? kCursorEmbedded : kCursorHidden;
    if (portal.cursor_modes & cursor) options.Add("cursor_mode", cursor);
    if (request.remember && portal.version >= kPersistVersion) {
      options.Add("persist_mode", kPersistUntilRevoked);
      if (!request.restore_token.empty()) options.Add("restore_token", request.restore_token);
    }
    Call("SelectSources", options, [this](GVariant* built) {
      return g_variant_new("(o@a{sv})", session_path_.c_str(), built);
    });
  }

  void Start() {
    Options options;
    const VariantPtr results = Call("Start", options, [this](GVariant* built) {
      return g_variant_new("(os@a{sv})", session_path_.c_str(), /*parent_window=*/"", built);
    });
    GVariant* streams =
        g_variant_lookup_value(results.get(), "streams", G_VARIANT_TYPE("a(ua{sv})"));
    if (!streams) ThrowUnavailable("The screen capture portal returned no stream.");
    const VariantPtr owned = Own(streams);
    if (g_variant_n_children(streams) == 0) {
      ThrowUnavailable("The screen capture portal returned no stream.");
    }
    const VariantPtr stream = Own(g_variant_get_child_value(streams, 0));
    g_variant_get_child(stream.get(), 0, "u", &node_id_);
    const char* token = nullptr;
    if (g_variant_lookup(results.get(), "restore_token", "&s", &token)) restore_token_ = token;
  }

  void OpenPipeWire() {
    GError* error = nullptr;
    GUnixFDList* fds = nullptr;
    Options options;
    GVariant* reply = g_dbus_connection_call_with_unix_fd_list_sync(
        bus_, kBusName, kObjectPath, kScreenCast, "OpenPipeWireRemote",
        g_variant_new("(o@a{sv})", session_path_.c_str(), options.Build()), G_VARIANT_TYPE("(h)"),
        G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &fds, cancellable_, &error);
    if (!reply) ThrowCallFailed("OpenPipeWireRemote", error);
    const VariantPtr owned = Own(reply);
    gint32 index = 0;
    g_variant_get(reply, "(h)", &index);
    fd_ = fds ? g_unix_fd_list_get(fds, index, &error) : -1;
    g_clear_object(&fds);
    if (fd_ < 0) ThrowCallFailed("OpenPipeWireRemote", error);
  }

  // Calls |method| and waits for the user's answer to it. Returns the results.
  template <typename MakeParameters>
  VariantPtr Call(const char* method, Options& options, MakeParameters make_parameters) {
    const std::string token = NewToken();
    const std::string path = ObjectPath("request", token);
    options.Add("handle_token", token);
    response_.reset();
    // Before the call: the answer can come before its reply.
    const guint subscription = g_dbus_connection_signal_subscribe(
        bus_, kBusName, kRequest, "Response", path.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
        OnResponse, this, nullptr);
    GSource* wake_up = g_cancellable_source_new(cancellable_);
    g_source_set_callback(wake_up, G_SOURCE_FUNC(+[](GCancellable*, gpointer) -> gboolean {
                            return G_SOURCE_REMOVE;
                          }), nullptr, nullptr);
    g_source_attach(wake_up, context_);

    GError* error = nullptr;
    GVariant* reply = g_dbus_connection_call_sync(
        bus_, kBusName, kObjectPath, kScreenCast, method, make_parameters(options.Build()),
        nullptr, G_DBUS_CALL_FLAGS_NONE, -1, cancellable_, &error);
    if (reply) {
      g_variant_unref(reply);
      while (!response_ && !closed_ && !g_cancellable_is_cancelled(cancellable_)) {
        g_main_context_iteration(context_, TRUE);
      }
    }
    g_source_destroy(wake_up);
    g_source_unref(wake_up);
    g_dbus_connection_signal_unsubscribe(bus_, subscription);

    if (!reply && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
      ThrowCallFailed(method, error);
    }
    g_clear_error(&error);
    if (!response_) {
      CallWithoutReply(path, kRequest, "Close");  // Takes the dialog off the screen.
      if (g_cancellable_is_cancelled(cancellable_)) ThrowCancelled();
      ThrowUnavailable("The screen capture portal ended the session.");
    }
    if (response_->code == kResponseCancelled) ThrowCancelled();
    if (response_->code != kResponseSuccess) {
      ThrowUnavailable(std::string("The screen capture portal refused the request (") + method +
                       ").");
    }
    return std::move(response_->results);
  }

  // Where the portal puts the object that we name |token|.
  std::string ObjectPath(const char* kind, const std::string& token) const {
    std::string sender = g_dbus_connection_get_unique_name(bus_) + 1;  // Without ":".
    std::replace(sender.begin(), sender.end(), '.', '_');
    return std::string(kObjectPath) + "/" + kind + "/" + sender + "/" + token;
  }

  void CallWithoutReply(const std::string& path, const char* interface, const char* method) {
    g_dbus_connection_call(bus_, kBusName, path.c_str(), interface, method, nullptr, nullptr,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, nullptr, nullptr, nullptr);
  }

  void SetClosed() {
    ClosedHandler handler;
    {
      std::lock_guard lock(mutex_);
      if (closed_) return;
      closed_ = true;
      handler = std::move(on_closed_);
      closed_changed_.notify_all();
    }
    if (handler) handler();
  }

  static void OnResponse(GDBusConnection*, const char*, const char*, const char*, const char*,
                         GVariant* parameters, gpointer user_data) {
    if (!g_variant_is_of_type(parameters, G_VARIANT_TYPE("(ua{sv})"))) return;
    guint32 code = 0;
    GVariant* results = nullptr;
    g_variant_get(parameters, "(u@a{sv})", &code, &results);
    static_cast<PortalSession*>(user_data)->response_.emplace(Response{code, Own(results)});
  }

  static void OnClosed(GDBusConnection*, const char*, const char*, const char*, const char*,
                       GVariant*, gpointer user_data) {
    static_cast<PortalSession*>(user_data)->SetClosed();
  }

  // The session is gone together with the portal.
  static void OnPortalVanished(GDBusConnection*, const char*, gpointer user_data) {
    static_cast<PortalSession*>(user_data)->SetClosed();
  }

  GDBusConnection* bus_;
  GCancellable* cancellable_;
  // Receives our D-Bus signals: during Negotiate() on the caller's thread,
  // then on |thread_|.
  GMainContext* context_;
  std::thread thread_;
  std::atomic<bool> stop_ = false;

  guint portal_watch_ = 0;
  guint closed_subscription_ = 0;
  std::optional<Response> response_;  // To the current request.
  std::string session_path_;
  uint32_t node_id_ = 0;
  int fd_ = -1;
  std::string restore_token_;

  std::mutex mutex_;
  std::condition_variable closed_changed_;
  std::atomic<bool> closed_ = false;  // Written with |mutex_| held.
  ClosedHandler on_closed_;
};

}  // namespace

ScreenCastPortal::ScreenCastPortal(GDBusConnection* bus)
    : bus_(bus ? G_DBUS_CONNECTION(g_object_ref(bus)) : nullptr),
      cancellable_(g_cancellable_new()) {}

ScreenCastPortal::~ScreenCastPortal() {
  g_clear_object(&bus_);
  g_object_unref(cancellable_);
}

std::unique_ptr<IScreenCastSession> ScreenCastPortal::Open(const ScreenCastRequest& request) {
  if (!bus_) {
    GError* error = nullptr;
    bus_ = g_bus_get_sync(G_BUS_TYPE_SESSION, cancellable_, &error);
    if (!bus_) ThrowCallFailed("session bus", error);
  }
  auto session = std::make_unique<PortalSession>(bus_, cancellable_);
  session->Negotiate(request);
  return session;
}

void ScreenCastPortal::Cancel() { g_cancellable_cancel(cancellable_); }

}  // namespace desktop_screen_recorder
