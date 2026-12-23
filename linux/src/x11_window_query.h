#ifndef DESKTOP_SCREEN_RECORDER_X11_WINDOW_QUERY_H_
#define DESKTOP_SCREEN_RECORDER_X11_WINDOW_QUERY_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "xcb_display.h"

namespace desktop_screen_recorder {

// A rectangle in screen coordinates.
struct ScreenRect {
  int32_t x;
  int32_t y;
  uint32_t width;
  uint32_t height;
};

// Asks the X server about the windows of other apps. They can be closed at any
// time: the answers are then empty.
class X11WindowQuery {
 public:
  // |display| must outlive this object.
  explicit X11WindowQuery(const XcbDisplay& display);

  // The windows that the window manager manages, topmost first; empty without
  // one.
  std::vector<xcb_window_t> List() const;

  // What the user sees of the window: with the title bar and borders of the
  // window manager, without the shadow that some apps draw themselves.
  // Empty if the window does not exist.
  std::optional<ScreenRect> VisibleBounds(xcb_window_t window) const;

  // The child of the root window that contains |window|: the frame that the
  // window manager put around it, or the window itself. XCB_NONE if the
  // window does not exist.
  xcb_window_t FrameOf(xcb_window_t window) const;

  // Whether the window is shown, also if others cover it.
  bool IsViewable(xcb_window_t window) const;

  std::string Title(xcb_window_t window) const;  // UTF-8.
  // Process of the window on this computer; 0 if unknown.
  uint32_t ProcessId(xcb_window_t window) const;
  bool IsMinimized(xcb_window_t window) const;
  // Whether the window is on the virtual desktop that is shown.
  bool IsOnCurrentDesktop(xcb_window_t window) const;
  // Whether a taskbar shows the window: not a panel, the desktop, a tool
  // window or alike.
  bool IsForTaskbar(xcb_window_t window) const;

 private:
  struct Property {
    xcb_atom_t type = XCB_NONE;
    std::string bytes;
  };

  xcb_atom_t Intern(const char* name) const;
  xcb_get_property_cookie_t Request(xcb_window_t window, xcb_atom_t property) const;
  Property Receive(xcb_get_property_cookie_t cookie) const;
  Property Get(xcb_window_t window, xcb_atom_t property) const;
  std::vector<uint32_t> GetNumbers(xcb_window_t window, xcb_atom_t property) const;

  const XcbDisplay& display_;
  const xcb_atom_t client_list_stacking_ = Intern("_NET_CLIENT_LIST_STACKING");
  const xcb_atom_t client_list_ = Intern("_NET_CLIENT_LIST");
  const xcb_atom_t frame_extents_ = Intern("_NET_FRAME_EXTENTS");
  const xcb_atom_t gtk_frame_extents_ = Intern("_GTK_FRAME_EXTENTS");
  const xcb_atom_t wm_name_ = Intern("_NET_WM_NAME");
  const xcb_atom_t wm_pid_ = Intern("_NET_WM_PID");
  const xcb_atom_t wm_state_ = Intern("_NET_WM_STATE");
  const xcb_atom_t state_hidden_ = Intern("_NET_WM_STATE_HIDDEN");
  const xcb_atom_t state_skip_taskbar_ = Intern("_NET_WM_STATE_SKIP_TASKBAR");
  const xcb_atom_t window_type_ = Intern("_NET_WM_WINDOW_TYPE");
  const xcb_atom_t type_normal_ = Intern("_NET_WM_WINDOW_TYPE_NORMAL");
  const xcb_atom_t type_dialog_ = Intern("_NET_WM_WINDOW_TYPE_DIALOG");
  const xcb_atom_t wm_desktop_ = Intern("_NET_WM_DESKTOP");
  const xcb_atom_t current_desktop_ = Intern("_NET_CURRENT_DESKTOP");
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_WINDOW_QUERY_H_
