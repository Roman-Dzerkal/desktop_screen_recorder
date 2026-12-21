#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_ACCESS_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_ACCESS_H_

namespace desktop_screen_recorder {

// Whether this process may hide the yellow capture border (Windows 11 and
// later). Asks the OS once per process and caches the answer; false when
// the API is missing or access is denied.
//
// Waits for an async WinRT call, so it must not run on an STA thread such
// as the Flutter UI thread.
bool IsBorderlessCaptureAllowed();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_ACCESS_H_
