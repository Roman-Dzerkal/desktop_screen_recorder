#ifndef DESKTOP_SCREEN_RECORDER_UNSUPPORTED_BACKEND_H_
#define DESKTOP_SCREEN_RECORDER_UNSUPPORTED_BACKEND_H_

#include <memory>
#include <vector>

#include "audio_device_provider.h"
#include "monitor_provider.h"
#include "recording_session_interface.h"
#include "screenshot.h"
#include "window_provider.h"

namespace desktop_screen_recorder {

// Stand-ins for the parts of the Linux backend that do not exist yet or that
// the display server does not allow. Every call fails with
// kUnsupportedPlatform.

inline constexpr char kNotImplementedYet[] = "Not implemented on Linux yet.";

[[noreturn]] inline void ThrowUnsupported(const char* reason = kNotImplementedYet) {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform, reason);
}

class UnsupportedMonitorProvider final : public IMonitorProvider {
 public:
  // |reason| must be a literal.
  explicit UnsupportedMonitorProvider(const char* reason = kNotImplementedYet) : reason_(reason) {}
  std::vector<MonitorInfo> List() const override { ThrowUnsupported(reason_); }

 private:
  const char* reason_;
};

class UnsupportedWindowProvider final : public IWindowProvider {
 public:
  // |reason| must be a literal.
  explicit UnsupportedWindowProvider(const char* reason = kNotImplementedYet) : reason_(reason) {}
  std::vector<WindowInfo> List() const override { ThrowUnsupported(reason_); }

 private:
  const char* reason_;
};

class UnsupportedAudioDeviceProvider final : public IAudioDeviceProvider {
 public:
  std::vector<AudioDeviceInfo> List() const override { ThrowUnsupported(); }
};

class UnsupportedScreenshotTaker final : public IScreenshotTaker {
 public:
  ScreenshotResult Take(const ScreenshotRequest&) override { ThrowUnsupported(); }
};

inline std::unique_ptr<IRecordingSession> CreateUnsupportedSession(const RecordingOptions&) {
  ThrowUnsupported();
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_UNSUPPORTED_BACKEND_H_
