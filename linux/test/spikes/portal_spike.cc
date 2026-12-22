// Experiment: capture through the ScreenCast portal and pipewiresrc.
//
// Answers: does the restore token work for an unsandboxed app, how frames
// arrive on a static screen, what a closed source looks like, whether the last
// frame can be held without a copy, and whether repeated captures leak.
#include <dirent.h>
#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <gst/app/gstappsink.h>
#include <gst/gst.h>
#include <gst/video/video.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace {

constexpr char kBus[] = "org.freedesktop.portal.Desktop";
constexpr char kPath[] = "/org/freedesktop/portal/desktop";
constexpr char kScreenCast[] = "org.freedesktop.portal.ScreenCast";

struct Options {
  int types = 1;    // 1 monitor, 2 window, 3 both.
  int cursor = 2;   // 1 hidden, 2 embedded.
  int seconds = 5;  // Per capture.
  int repeat = 1;
  gboolean hold = FALSE;         // Keep the last sample instead of dropping it.
  gboolean always_copy = FALSE;  // pipewiresrc always-copy.
  char* token_file = nullptr;
  char* dump_file = nullptr;  // The last frame, raw; needs |hold|.
};

double Now() { return g_get_monotonic_time() / 1e6; }

int OpenFds() {
  int count = -3;  // ".", ".." and the directory itself.
  DIR* dir = opendir("/proc/self/fd");
  while (readdir(dir)) ++count;
  closedir(dir);
  return count;
}

long RssKb() {
  std::ifstream statm("/proc/self/statm");
  long size = 0, resident = 0;
  statm >> size >> resident;
  return resident * (sysconf(_SC_PAGESIZE) / 1024);
}

[[noreturn]] void Throw(const char* what, GError* error) {
  std::string message = std::string(what) + ": " + (error ? error->message : "unknown");
  g_clear_error(&error);
  throw std::runtime_error(message);
}

// One portal request: subscribes to its Response before making the call.
class PortalRequest {
 public:
  explicit PortalRequest(GDBusConnection* bus) : bus_(bus), loop_(g_main_loop_new(nullptr, FALSE)) {
    static int counter = 0;
    token_ = "dsr_spike_" + std::to_string(getpid()) + "_" + std::to_string(++counter);
    std::string sender = g_dbus_connection_get_unique_name(bus) + 1;
    std::replace(sender.begin(), sender.end(), '.', '_');
    const std::string path = std::string(kPath) + "/request/" + sender + "/" + token_;
    subscription_ = g_dbus_connection_signal_subscribe(
        bus, kBus, "org.freedesktop.portal.Request", "Response", path.c_str(), nullptr,
        G_DBUS_SIGNAL_FLAGS_NONE, OnResponse, this, nullptr);
  }
  ~PortalRequest() {
    g_dbus_connection_signal_unsubscribe(bus_, subscription_);
    if (results_) g_variant_unref(results_);
    g_main_loop_unref(loop_);
  }
  const char* token() const { return token_.c_str(); }

  // Returns the results; the caller does not own them. Throws on refusal.
  GVariant* Call(const char* method, GVariant* parameters) {
    GError* error = nullptr;
    GVariant* reply =
        g_dbus_connection_call_sync(bus_, kBus, kPath, kScreenCast, method, parameters, nullptr,
                                    G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &error);
    if (!reply) Throw(method, error);
    g_variant_unref(reply);
    if (!results_) g_main_loop_run(loop_);
    if (code_ != 0) {
      throw std::runtime_error(std::string(method) + ": response " + std::to_string(code_) +
                               (code_ == 1 ? " (cancelled by the user)" : " (ended otherwise)"));
    }
    return results_;
  }

 private:
  static void OnResponse(GDBusConnection*, const char*, const char*, const char*, const char*,
                         GVariant* parameters, gpointer self) {
    auto* request = static_cast<PortalRequest*>(self);
    g_variant_get(parameters, "(u@a{sv})", &request->code_, &request->results_);
    g_main_loop_quit(request->loop_);
  }

  GDBusConnection* bus_;
  GMainLoop* loop_;
  std::string token_;
  guint subscription_ = 0;
  guint32 code_ = 0;
  GVariant* results_ = nullptr;
};

struct Capture {
  GMainLoop* loop = nullptr;
  bool hold = false;
  double started = 0;
  std::mutex mutex;
  GstSample* last = nullptr;
  std::string caps;
  std::string crop;
  int frames = 0;
  double first = 0, previous = 0, max_gap = 0;
};

GstFlowReturn OnSample(GstAppSink* sink, gpointer data) {
  auto* capture = static_cast<Capture*>(data);
  GstSample* sample = gst_app_sink_pull_sample(sink);
  if (!sample) return GST_FLOW_EOS;
  const double now = Now();
  std::lock_guard lock(capture->mutex);
  gchar* caps = gst_caps_to_string(gst_sample_get_caps(sample));
  if (capture->caps != caps) {
    capture->caps = caps;
    printf("  +%.2fs caps: %s\n", now - capture->started, caps);
  }
  g_free(caps);
  const auto* meta = gst_buffer_get_video_crop_meta(gst_sample_get_buffer(sample));
  const std::string crop = meta ? std::to_string(meta->width) + "x" + std::to_string(meta->height) +
                                      " at " + std::to_string(meta->x) + "," +
                                      std::to_string(meta->y)
                                : "none";
  if (capture->crop != crop) {
    capture->crop = crop;
    printf("  +%.2fs crop: %s\n", now - capture->started, crop.c_str());
  }
  if (capture->frames++ == 0) {
    capture->first = now;
    GstMemory* memory = gst_buffer_peek_memory(gst_sample_get_buffer(sample), 0);
    printf("  first frame after %.0f ms, memory %s\n", (now - capture->started) * 1000,
           memory->allocator ? memory->allocator->mem_type : "?");
  } else {
    capture->max_gap = std::max(capture->max_gap, now - capture->previous);
  }
  capture->previous = now;
  if (capture->hold) std::swap(capture->last, sample);
  if (sample) gst_sample_unref(sample);
  return GST_FLOW_OK;
}

gboolean OnBusMessage(GstBus*, GstMessage* message, gpointer data) {
  auto* capture = static_cast<Capture*>(data);
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_ERROR) {
    GError* error = nullptr;
    gst_message_parse_error(message, &error, nullptr);
    printf("  +%.2fs pipeline ERROR: %s\n", Now() - capture->started, error->message);
    g_clear_error(&error);
    g_main_loop_quit(capture->loop);
  } else if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS) {
    printf("  +%.2fs pipeline EOS\n", Now() - capture->started);
    g_main_loop_quit(capture->loop);
  }
  return G_SOURCE_CONTINUE;
}

void OnSessionClosed(GDBusConnection*, const char*, const char*, const char*, const char*,
                     GVariant*, gpointer data) {
  auto* capture = static_cast<Capture*>(data);
  printf("  +%.2fs portal Session.Closed\n", Now() - capture->started);
  g_main_loop_quit(capture->loop);
}

std::string ReadToken(const char* path) {
  std::string token;
  if (path) std::getline(std::ifstream(path) >> std::ws, token);
  return token;
}

void RunCapture(GDBusConnection* bus, const Options& options) {
  std::string session;
  {
    PortalRequest request(bus);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(request.token()));
    g_variant_builder_add(&b, "{sv}", "session_handle_token",
                          g_variant_new_string(request.token()));
    const char* handle = nullptr;
    GVariant* results = request.Call("CreateSession", g_variant_new("(a{sv})", &b));
    if (!g_variant_lookup(results, "session_handle", "&s", &handle)) Throw("session", nullptr);
    session = handle;
  }
  {
    PortalRequest request(bus);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(request.token()));
    g_variant_builder_add(&b, "{sv}", "types", g_variant_new_uint32(options.types));
    g_variant_builder_add(&b, "{sv}", "cursor_mode", g_variant_new_uint32(options.cursor));
    if (options.token_file) {
      g_variant_builder_add(&b, "{sv}", "persist_mode", g_variant_new_uint32(2));
      const std::string token = ReadToken(options.token_file);
      printf("  restore token: %s\n", token.empty() ? "none" : "sent");
      if (!token.empty()) {
        g_variant_builder_add(&b, "{sv}", "restore_token", g_variant_new_string(token.c_str()));
      }
    }
    request.Call("SelectSources", g_variant_new("(oa{sv})", session.c_str(), &b));
  }

  guint32 node = 0;
  {
    PortalRequest request(bus);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&b, "{sv}", "handle_token", g_variant_new_string(request.token()));
    const double asked = Now();
    GVariant* results = request.Call("Start", g_variant_new("(osa{sv})", session.c_str(), "", &b));
    printf("  Start answered after %.0f ms\n", (Now() - asked) * 1000);
    GVariant* streams = g_variant_lookup_value(results, "streams", G_VARIANT_TYPE("a(ua{sv})"));
    if (!streams || g_variant_n_children(streams) == 0) Throw("streams", nullptr);
    gchar* text = g_variant_print(streams, FALSE);
    printf("  streams: %s\n", text);
    g_free(text);
    GVariant* properties = nullptr;
    g_variant_get_child(streams, 0, "(u@a{sv})", &node, &properties);
    g_variant_unref(properties);
    g_variant_unref(streams);
    const char* token = nullptr;
    const bool restored = g_variant_lookup(results, "restore_token", "&s", &token);
    printf("  new restore token: %s\n", restored ? "yes" : "no");
    if (restored && options.token_file) std::ofstream(options.token_file) << token;
  }

  GError* error = nullptr;
  GUnixFDList* fds = nullptr;
  GVariantBuilder b;
  g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
  GVariant* reply = g_dbus_connection_call_with_unix_fd_list_sync(
      bus, kBus, kPath, kScreenCast, "OpenPipeWireRemote",
      g_variant_new("(oa{sv})", session.c_str(), &b), G_VARIANT_TYPE("(h)"),
      G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &fds, nullptr, &error);
  if (!reply) Throw("OpenPipeWireRemote", error);
  gint32 index = 0;
  g_variant_get(reply, "(h)", &index);
  const int fd = g_unix_fd_list_get(fds, index, &error);
  g_variant_unref(reply);
  g_object_unref(fds);
  if (fd < 0) Throw("fd", error);

  Capture capture;
  capture.hold = options.hold;
  capture.loop = g_main_loop_new(nullptr, FALSE);
  const guint closed = g_dbus_connection_signal_subscribe(
      bus, kBus, "org.freedesktop.portal.Session", "Closed", session.c_str(), nullptr,
      G_DBUS_SIGNAL_FLAGS_NONE, OnSessionClosed, &capture, nullptr);

  gchar* description = g_strdup_printf(
      "pipewiresrc name=src fd=%d path=%u do-timestamp=true always-copy=%s ! video/x-raw ! "
      "appsink name=sink sync=false max-buffers=1 drop=true",
      fd, node, options.always_copy ? "true" : "false");
  GstElement* pipeline = gst_parse_launch(description, &error);
  g_free(description);
  if (!pipeline) Throw("pipeline", error);
  GstElement* sink = gst_bin_get_by_name(GST_BIN(pipeline), "sink");
  GstAppSinkCallbacks callbacks{};
  callbacks.new_sample = OnSample;
  gst_app_sink_set_callbacks(GST_APP_SINK(sink), &callbacks, &capture, nullptr);
  GstBus* gst_bus = gst_element_get_bus(pipeline);
  const guint watch = gst_bus_add_watch(gst_bus, OnBusMessage, &capture);

  capture.started = Now();
  gst_element_set_state(pipeline, GST_STATE_PLAYING);
  const guint timer = g_timeout_add_once(
      options.seconds * 1000, [](gpointer loop) { g_main_loop_quit(static_cast<GMainLoop*>(loop)); },
      capture.loop);
  g_main_loop_run(capture.loop);
  const double ended = Now();
  if (GSource* source = g_main_context_find_source_by_id(nullptr, timer)) g_source_destroy(source);

  gst_element_set_state(pipeline, GST_STATE_NULL);
  printf("  %d frames in %.1f s, longest gap %.0f ms, silent for the last %.0f ms\n",
         capture.frames, ended - capture.started, capture.max_gap * 1000,
         capture.frames ? (ended - capture.previous) * 1000 : 0);
  GstMapInfo map;
  if (capture.last && options.dump_file &&
      gst_buffer_map(gst_sample_get_buffer(capture.last), &map, GST_MAP_READ)) {
    std::ofstream(options.dump_file, std::ios::binary)
        .write(reinterpret_cast<const char*>(map.data), static_cast<std::streamsize>(map.size));
    gst_buffer_unmap(gst_sample_get_buffer(capture.last), &map);
  }
  if (capture.last) gst_sample_unref(capture.last);
  g_source_remove(watch);
  gst_object_unref(gst_bus);
  gst_object_unref(sink);
  gst_object_unref(pipeline);
  close(fd);
  g_dbus_connection_signal_unsubscribe(bus, closed);
  g_main_loop_unref(capture.loop);
  GVariant* done =
      g_dbus_connection_call_sync(bus, kBus, session.c_str(), "org.freedesktop.portal.Session",
                                  "Close", nullptr, nullptr, G_DBUS_CALL_FLAGS_NONE, -1, nullptr,
                                  nullptr);  // Fails if the session is already closed.
  if (done) g_variant_unref(done);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  Options options;
  const GOptionEntry entries[] = {
      {"types", 0, 0, G_OPTION_ARG_INT, &options.types, "1 monitor, 2 window, 3 both", nullptr},
      {"cursor", 0, 0, G_OPTION_ARG_INT, &options.cursor, "1 hidden, 2 embedded", nullptr},
      {"seconds", 0, 0, G_OPTION_ARG_INT, &options.seconds, "Length of a capture", nullptr},
      {"repeat", 0, 0, G_OPTION_ARG_INT, &options.repeat, "Number of captures", nullptr},
      {"hold", 0, 0, G_OPTION_ARG_NONE, &options.hold, "Keep the last frame", nullptr},
      {"always-copy", 0, 0, G_OPTION_ARG_NONE, &options.always_copy, "Copy buffers", nullptr},
      {"token-file", 0, 0, G_OPTION_ARG_FILENAME, &options.token_file, "Restore token", nullptr},
      {"dump", 0, 0, G_OPTION_ARG_FILENAME, &options.dump_file, "Last frame, with --hold", nullptr},
      {nullptr, 0, 0, G_OPTION_ARG_NONE, nullptr, nullptr, nullptr}};
  GError* error = nullptr;
  GOptionContext* context = g_option_context_new(nullptr);
  g_option_context_add_main_entries(context, entries, nullptr);
  g_option_context_add_group(context, gst_init_get_option_group());
  const bool parsed = g_option_context_parse(context, &argc, &argv, &error);
  g_option_context_free(context);
  if (!parsed) {
    fprintf(stderr, "%s\n", error->message);
    return 2;
  }
  GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
  if (!bus) {
    fprintf(stderr, "%s\n", error->message);
    return 1;
  }
  int result = 0;
  try {
    for (int i = 0; i < options.repeat; ++i) {
      printf("capture %d\n", i + 1);
      RunCapture(bus, options);
      printf("  fds %d, rss %ld KB\n", OpenFds(), RssKb());
    }
  } catch (const std::exception& e) {
    printf("  FAILED: %s\n", e.what());
    result = 1;
  }
  g_object_unref(bus);
  return result;
}
