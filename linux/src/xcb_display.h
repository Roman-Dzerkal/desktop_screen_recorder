#ifndef DESKTOP_SCREEN_RECORDER_XCB_DISPLAY_H_
#define DESKTOP_SCREEN_RECORDER_XCB_DISPLAY_H_

#include <xcb/xcb.h>

#include <cstdlib>
#include <memory>

namespace desktop_screen_recorder {

struct XcbFree {
  void operator()(void* data) const { free(data); }
};
// A reply or an error from the X server.
template <typename T>
using XcbReply = std::unique_ptr<T, XcbFree>;

// A connection to the X server.
//
// XCB returns errors as replies. Xlib ends the whole application by default,
// e.g. when a window is closed right before a request about it.
class XcbDisplay {
 public:
  // Throws RecorderErrorException(kCaptureUnavailable).
  XcbDisplay();
  ~XcbDisplay();
  XcbDisplay(const XcbDisplay&) = delete;
  XcbDisplay& operator=(const XcbDisplay&) = delete;

  xcb_connection_t* get() const { return connection_; }
  const xcb_screen_t& screen() const { return *screen_; }
  xcb_window_t root() const { return screen_->root; }

  // Whether the request behind |cookie|, a "checked" one, succeeded.
  bool Succeeded(xcb_void_cookie_t cookie) const;

  // Throws RecorderErrorException(kCaptureUnavailable) if the connection was
  // lost.
  void CheckConnection() const;

 private:
  xcb_connection_t* connection_;
  xcb_screen_t* screen_ = nullptr;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_XCB_DISPLAY_H_
