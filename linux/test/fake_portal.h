#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_PORTAL_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_PORTAL_H_

#include <gio/gio.h>

#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

// A private D-Bus session bus (needs dbus-daemon).
class PrivateBus {
 public:
  PrivateBus();
  ~PrivateBus();
  PrivateBus(const PrivateBus&) = delete;
  PrivateBus& operator=(const PrivateBus&) = delete;

  // A new connection; the caller owns it.
  GDBusConnection* Connect() const;

 private:
  // GTestDBus removes these variables when it starts and when it stops; other
  // tests of the same process need them.
  struct Variable {
    const char* name;
    std::optional<std::string> value;
  };
  static Variable Read(const char* name);
  static void Restore(const Variable& variable);

  const Variable display_ = Read("DISPLAY");
  const Variable runtime_dir_ = Read("XDG_RUNTIME_DIR");
  const Variable session_bus_ = Read("DBUS_SESSION_BUS_ADDRESS");
  GTestDBus* bus_;
};

// Implements the ScreenCast portal without a dialog. Set the public members
// before the calls that use them.
class FakePortal {
 public:
  explicit FakePortal(const PrivateBus& bus);
  ~FakePortal();  // Leaves the bus.

  FakePortal(const FakePortal&) = delete;
  FakePortal& operator=(const FakePortal&) = delete;

  guint32 version = 5;
  guint32 source_types = 7;
  guint32 cursor_modes = 7;
  // The response code per method; success if absent.
  std::map<std::string, guint32> response_codes;
  // Called instead of answering Start, on the portal's thread: the dialog
  // stays open.
  std::function<void()> on_dialog_open;
  bool has_stream = true;
  std::string restore_token;  // Returned by Start unless empty.

  // The user stops sharing, or the window is closed.
  void CloseSession();

  // Options of the last SelectSources, e.g. "types" -> "uint32 1".
  std::map<std::string, std::string> selected() const;
  int closed_requests() const;
  int closed_sessions() const;  // Closed by the client.
  // Whether what is written here can be read from the client's PipeWire
  // connection.
  int pipewire_peer() const { return pipe_[1]; }

 private:
  static void OnCall(GDBusConnection* bus, const char* sender, const char* path,
                     const char* interface, const char* method, GVariant* parameters,
                     GDBusMethodInvocation* invocation, gpointer self);
  static GVariant* OnGetProperty(GDBusConnection* bus, const char* sender, const char* path,
                                 const char* interface, const char* property, GError** error,
                                 gpointer self);
  void HandleScreenCast(const std::string& sender, const std::string& method,
                        GVariant* parameters, GDBusMethodInvocation* invocation);
  void Register(const std::string& path, int interface);
  void RunOnThread(const std::function<void()>& task);

  mutable std::mutex mutex_;
  std::map<std::string, std::string> selected_;
  int closed_requests_ = 0;
  int closed_sessions_ = 0;

  int pipe_[2];
  GMainContext* context_;
  GMainLoop* loop_;
  GDBusNodeInfo* node_info_;
  GDBusConnection* bus_ = nullptr;
  std::string session_path_;
  std::thread thread_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_PORTAL_H_
