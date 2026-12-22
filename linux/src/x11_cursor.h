#ifndef DESKTOP_SCREEN_RECORDER_X11_CURSOR_H_
#define DESKTOP_SCREEN_RECORDER_X11_CURSOR_H_

#include <memory>
#include <optional>

#include "cursor_overlay.h"

namespace desktop_screen_recorder {

// Reads the mouse cursor of the X11 display. Used from a single thread.
class X11Cursor {
 public:
  X11Cursor();
  ~X11Cursor();

  // The cursor in screen coordinates; empty if the server cannot tell.
  std::optional<CursorImage> Get();

 private:
  struct Connection;
  std::unique_ptr<Connection> connection_;  // Null without XFixes.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_CURSOR_H_
