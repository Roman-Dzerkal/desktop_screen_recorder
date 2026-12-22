#ifndef DESKTOP_SCREEN_RECORDER_X11_SCREEN_GRABBER_H_
#define DESKTOP_SCREEN_RECORDER_X11_SCREEN_GRABBER_H_

#include <cstdint>
#include <memory>

#include "geometry.h"
#include "gst_ptr.h"

namespace desktop_screen_recorder {

// Copies parts of the X11 screen through shared memory. Used from a single
// thread.
//
// Uses XCB, not Xlib or ximagesrc: when a monitor is unplugged, the part to
// copy can end up outside the screen, and an X error in Xlib ends the whole
// application by default.
class X11ScreenGrabber {
 public:
  // Throws RecorderErrorException(kCaptureUnavailable) if the X server cannot
  // be reached, is remote or has an unusual pixel format.
  X11ScreenGrabber();
  ~X11ScreenGrabber();

  // Copies |size| pixels at |x|, |y| of the screen: BGRx rows of width * 4
  // bytes. Returns null if the area is not completely on the screen (any
  // more). The memory is reused once the buffer is released, which may be
  // after the grabber is destroyed. Throws RecorderErrorException.
  GstBufferPtr Grab(int32_t x, int32_t y, VideoSize size);

 private:
  struct Connection;
  std::shared_ptr<Connection> connection_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_SCREEN_GRABBER_H_
