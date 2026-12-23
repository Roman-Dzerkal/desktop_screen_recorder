#include "xcb_display.h"

#include "recorder_error.h"

namespace desktop_screen_recorder {

XcbDisplay::XcbDisplay() {
  int number = 0;
  connection_ = xcb_connect(nullptr, &number);
  if (xcb_connection_has_error(connection_)) {
    xcb_disconnect(connection_);
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "The X server could not be reached.");
  }
  xcb_screen_iterator_t screens = xcb_setup_roots_iterator(xcb_get_setup(connection_));
  for (; screens.rem > 1 && number > 0; --number) xcb_screen_next(&screens);
  screen_ = screens.data;
}

XcbDisplay::~XcbDisplay() { xcb_disconnect(connection_); }

bool XcbDisplay::Succeeded(xcb_void_cookie_t cookie) const {
  const XcbReply<xcb_generic_error_t> error(xcb_request_check(connection_, cookie));
  return !error && !xcb_connection_has_error(connection_);
}

void XcbDisplay::CheckConnection() const {
  if (xcb_connection_has_error(connection_)) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "The connection to the X server was lost.");
  }
}

}  // namespace desktop_screen_recorder
