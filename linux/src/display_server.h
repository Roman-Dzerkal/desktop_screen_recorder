#ifndef DESKTOP_SCREEN_RECORDER_DISPLAY_SERVER_H_
#define DESKTOP_SCREEN_RECORDER_DISPLAY_SERVER_H_

namespace desktop_screen_recorder {

enum class DisplayServer { kX11, kWayland };

// The display server of the session, given the environment variable
// WAYLAND_DISPLAY (may be null). An app that runs through XWayland is in a
// Wayland session: it cannot see the screen through X11.
constexpr DisplayServer DisplayServerFor(const char* wayland_display) {
  return wayland_display && *wayland_display ? DisplayServer::kWayland : DisplayServer::kX11;
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_DISPLAY_SERVER_H_
