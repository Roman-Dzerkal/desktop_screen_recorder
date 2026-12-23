#include "test/fake_portal.h"

#include <gio/gunixfdlist.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <algorithm>
#include <future>

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr char kBusName[] = "org.freedesktop.portal.Desktop";
constexpr char kObjectPath[] = "/org/freedesktop/portal/desktop";
constexpr char kInterfaces[] = R"(<node>
  <interface name="org.freedesktop.portal.ScreenCast">
    <method name="CreateSession">
      <arg type="a{sv}" direction="in"/><arg type="o" direction="out"/>
    </method>
    <method name="SelectSources">
      <arg type="o" direction="in"/><arg type="a{sv}" direction="in"/>
      <arg type="o" direction="out"/>
    </method>
    <method name="Start">
      <arg type="o" direction="in"/><arg type="s" direction="in"/>
      <arg type="a{sv}" direction="in"/><arg type="o" direction="out"/>
    </method>
    <method name="OpenPipeWireRemote">
      <arg type="o" direction="in"/><arg type="a{sv}" direction="in"/>
      <arg type="h" direction="out"/>
    </method>
    <property name="version" type="u" access="read"/>
    <property name="AvailableSourceTypes" type="u" access="read"/>
    <property name="AvailableCursorModes" type="u" access="read"/>
  </interface>
  <interface name="org.freedesktop.portal.Request"><method name="Close"/></interface>
  <interface name="org.freedesktop.portal.Session"><method name="Close"/></interface>
</node>)";
enum Interface { kScreenCast, kRequest, kSession };

std::string ObjectPath(const char* kind, std::string sender, const std::string& token) {
  sender.erase(0, 1);
  std::replace(sender.begin(), sender.end(), '.', '_');
  return std::string(kObjectPath) + "/" + kind + "/" + sender + "/" + token;
}

std::string Lookup(GVariant* options, const char* key) {
  const char* value = "";
  g_variant_lookup(options, key, "&s", &value);
  return value;
}

}  // namespace

PrivateBus::PrivateBus() : bus_(g_test_dbus_new(G_TEST_DBUS_NONE)) {
  g_test_dbus_up(bus_);
  Restore(display_);
  Restore(runtime_dir_);
}

PrivateBus::~PrivateBus() {
  g_test_dbus_down(bus_);
  g_object_unref(bus_);
  Restore(display_);
  Restore(runtime_dir_);
  Restore(session_bus_);
}

PrivateBus::Variable PrivateBus::Read(const char* name) {
  const char* value = g_getenv(name);
  return {name, value ? std::optional<std::string>(value) : std::nullopt};
}

void PrivateBus::Restore(const Variable& variable) {
  if (variable.value) g_setenv(variable.name, variable.value->c_str(), TRUE);
}

GDBusConnection* PrivateBus::Connect() const {
  GError* error = nullptr;
  GDBusConnection* connection = g_dbus_connection_new_for_address_sync(
      g_test_dbus_get_bus_address(bus_),
      static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
                                        G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
      nullptr, nullptr, &error);
  if (!connection) ADD_FAILURE() << error->message;
  return connection;
}

FakePortal::FakePortal(const PrivateBus& bus)
    : context_(g_main_context_new()),
      loop_(g_main_loop_new(context_, FALSE)),
      node_info_(g_dbus_node_info_new_for_xml(kInterfaces, nullptr)) {
  EXPECT_EQ(pipe(pipe_), 0);
  std::promise<void> ready;
  thread_ = std::thread([&] {
    g_main_context_push_thread_default(context_);
    bus_ = bus.Connect();
    Register(kObjectPath, kScreenCast);
    g_variant_unref(g_dbus_connection_call_sync(
        bus_, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
        "RequestName", g_variant_new("(su)", kBusName, 0), nullptr, G_DBUS_CALL_FLAGS_NONE, -1,
        nullptr, nullptr));
    ready.set_value();
    g_main_loop_run(loop_);
    g_dbus_connection_close_sync(bus_, nullptr, nullptr);
    g_object_unref(bus_);
    g_main_context_pop_thread_default(context_);
  });
  ready.get_future().wait();
}

FakePortal::~FakePortal() {
  RunOnThread([this] { g_main_loop_quit(loop_); });
  thread_.join();
  g_main_loop_unref(loop_);
  g_main_context_unref(context_);
  g_dbus_node_info_unref(node_info_);
  close(pipe_[0]);
  close(pipe_[1]);
}

void FakePortal::RunOnThread(const std::function<void()>& task) {
  std::promise<void> done;
  std::function<void()> run = [&] {
    task();
    done.set_value();
  };
  GSource* source = g_idle_source_new();
  g_source_set_callback(
      source,
      [](gpointer data) -> gboolean {
        (*static_cast<std::function<void()>*>(data))();
        return G_SOURCE_REMOVE;
      },
      &run, nullptr);
  g_source_attach(source, context_);
  g_source_unref(source);
  done.get_future().wait();
}

void FakePortal::Register(const std::string& path, int interface) {
  static const GDBusInterfaceVTable kVtable = {OnCall, OnGetProperty, nullptr, {}};
  g_dbus_connection_register_object(bus_, path.c_str(), node_info_->interfaces[interface],
                                    &kVtable, this, nullptr, nullptr);
}

void FakePortal::CloseSession() {
  RunOnThread([this] {
    g_dbus_connection_emit_signal(bus_, nullptr, session_path_.c_str(),
                                  "org.freedesktop.portal.Session", "Closed",
                                  g_variant_new("(a{sv})", nullptr), nullptr);
  });
}

std::map<std::string, std::string> FakePortal::selected() const {
  std::lock_guard lock(mutex_);
  return selected_;
}

int FakePortal::closed_requests() const {
  std::lock_guard lock(mutex_);
  return closed_requests_;
}

int FakePortal::closed_sessions() const {
  std::lock_guard lock(mutex_);
  return closed_sessions_;
}

GVariant* FakePortal::OnGetProperty(GDBusConnection*, const char*, const char*, const char*,
                                    const char* property, GError**, gpointer user_data) {
  const auto* self = static_cast<FakePortal*>(user_data);
  const std::string name = property;
  return g_variant_new_uint32(name == "version"                ? self->version
                              : name == "AvailableSourceTypes" ? self->source_types
                                                               : self->cursor_modes);
}

void FakePortal::OnCall(GDBusConnection*, const char* sender, const char*, const char* interface,
                        const char* method, GVariant* parameters,
                        GDBusMethodInvocation* invocation, gpointer user_data) {
  auto* self = static_cast<FakePortal*>(user_data);
  const std::string name = interface;
  if (name == "org.freedesktop.portal.ScreenCast") {
    self->HandleScreenCast(sender, method, parameters, invocation);
    return;
  }
  {
    std::lock_guard lock(self->mutex_);
    ++(name == "org.freedesktop.portal.Request" ? self->closed_requests_ : self->closed_sessions_);
  }
  g_dbus_method_invocation_return_value(invocation, nullptr);
}

void FakePortal::HandleScreenCast(const std::string& sender, const std::string& method,
                                  GVariant* parameters, GDBusMethodInvocation* invocation) {
  if (method == "OpenPipeWireRemote") {
    GUnixFDList* fds = g_unix_fd_list_new();
    const int index = g_unix_fd_list_append(fds, pipe_[0], nullptr);
    g_dbus_method_invocation_return_value_with_unix_fd_list(invocation,
                                                            g_variant_new("(h)", index), fds);
    g_object_unref(fds);
    return;
  }

  // The options are the last argument.
  GVariant* options =
      g_variant_get_child_value(parameters, g_variant_n_children(parameters) - 1);
  const std::string request = ObjectPath("request", sender, Lookup(options, "handle_token"));
  Register(request, kRequest);

  GVariantBuilder results;
  g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
  if (method == "CreateSession") {
    session_path_ = ObjectPath("session", sender, Lookup(options, "session_handle_token"));
    Register(session_path_, kSession);
    g_variant_builder_add(&results, "{sv}", "session_handle",
                          g_variant_new_string(session_path_.c_str()));
  } else if (method == "SelectSources") {
    std::lock_guard lock(mutex_);
    selected_.clear();
    GVariantIter iterator;
    const char* key = nullptr;
    GVariant* value = nullptr;
    g_variant_iter_init(&iterator, options);
    while (g_variant_iter_next(&iterator, "{&sv}", &key, &value)) {
      char* text = g_variant_print(value, TRUE);
      selected_[key] = text;
      g_free(text);
      g_variant_unref(value);
    }
  } else if (has_stream) {
    g_variant_builder_add(&results, "{sv}", "streams",
                          g_variant_new_parsed("[(uint32 42, {'source_type': <uint32 1>})]"));
    if (!restore_token.empty()) {
      g_variant_builder_add(&results, "{sv}", "restore_token",
                            g_variant_new_string(restore_token.c_str()));
    }
  }
  g_variant_unref(options);
  GVariant* built = g_variant_ref_sink(g_variant_builder_end(&results));

  const bool dialog = method == "Start" && on_dialog_open;
  if (!dialog) {
    // Before the reply to the call, which a real portal may do too.
    const auto code = response_codes.find(method);
    g_dbus_connection_emit_signal(
        bus_, sender.c_str(), request.c_str(), "org.freedesktop.portal.Request", "Response",
        g_variant_new("(u@a{sv})", code == response_codes.end() ? 0 : code->second, built),
        nullptr);
  }
  g_variant_unref(built);
  g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", request.c_str()));
  if (dialog) on_dialog_open();
}

}  // namespace test
}  // namespace desktop_screen_recorder
