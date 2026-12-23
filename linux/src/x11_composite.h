#ifndef DESKTOP_SCREEN_RECORDER_X11_COMPOSITE_H_
#define DESKTOP_SCREEN_RECORDER_X11_COMPOSITE_H_

#include <cstdint>

#include "xcb_display.h"

namespace desktop_screen_recorder {

// The Composite extension of the X server: it keeps the picture of a window
// also where other windows cover it.
//
// libxcb-composite is not among the packages that GTK installs, so the few
// requests are written here.
class X11Composite {
 public:
  // |display| must outlive this object. Throws
  // RecorderErrorException(kCaptureUnavailable) without the extension.
  explicit X11Composite(const XcbDisplay& display);

  // Keeps the picture of the top-level window |window| until Unredirect() or
  // until the connection is closed. Returns false if the window is gone.
  bool Redirect(xcb_window_t window) const;
  void Unredirect(xcb_window_t window) const;

  // The current picture of a redirected window; the caller frees it. It does
  // not follow when the window is resized or hidden and shown again. Returns
  // XCB_NONE if the window is hidden or gone.
  xcb_pixmap_t NamePixmap(xcb_window_t window) const;

 private:
  const XcbDisplay& display_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_COMPOSITE_H_
