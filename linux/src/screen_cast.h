#ifndef DESKTOP_SCREEN_RECORDER_SCREEN_CAST_H_
#define DESKTOP_SCREEN_RECORDER_SCREEN_CAST_H_

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace desktop_screen_recorder {

// What the user may choose in the dialog of the system, and how it is shown
// in the video.
struct ScreenCastRequest {
  bool monitors = true;
  bool windows = false;
  bool show_cursor = true;
  // Ask for a token that repeats the choice without the dialog.
  bool remember = false;
  // From an earlier session; may be empty. If it is not valid anymore, the
  // dialog appears.
  std::string restore_token;
};

// Access to the monitor or window the user has chosen. Ends with the object.
class IScreenCastSession {
 public:
  using ClosedHandler = std::function<void()>;

  virtual ~IScreenCastSession() = default;

  // The PipeWire connection, owned by the session, and the node to read.
  virtual int pipewire_fd() const = 0;
  virtual uint32_t node_id() const = 0;

  // Repeats this choice, once. Empty if there is none.
  virtual std::string restore_token() const = 0;

  // |handler| is called once, on a background thread, when the monitor or
  // window goes away or the user stops sharing it; right away if that has
  // already happened. Call it at most once.
  virtual void SetClosedHandler(ClosedHandler handler) = 0;

  // Returns whether the session was closed, waiting for it up to |timeout|.
  virtual bool WaitUntilClosed(std::chrono::milliseconds timeout) = 0;
};

// Asks the user what to record.
class IScreenCastPortal {
 public:
  virtual ~IScreenCastPortal() = default;

  // Blocks while the dialog is open. Throws RecorderErrorException:
  // kSelectionCancelled if the user closed it, kUnsupportedPlatform if the
  // system has no such dialog, kCaptureUnavailable for other failures.
  virtual std::unique_ptr<IScreenCastSession> Open(const ScreenCastRequest& request) = 0;

  // Closes an open dialog; this and every later Open() fails with
  // kSelectionCancelled. Can be called from any thread.
  virtual void Cancel() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREEN_CAST_H_
