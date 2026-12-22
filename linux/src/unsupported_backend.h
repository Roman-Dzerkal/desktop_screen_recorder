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

// Stand-ins for the parts of the Linux backend that do not exist yet. Every
// call fails with kUnsupportedPlatform.

[[noreturn]] inline void ThrowUnsupported() {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform, "Not implemented on Linux yet.");
}

class UnsupportedMonitorProvider final : public IMonitorProvider {
 public:
  std::vector<MonitorInfo> List() const override { ThrowUnsupported(); }
};

class UnsupportedWindowProvider final : public IWindowProvider {
 public:
  std::vector<WindowInfo> List() const override { ThrowUnsupported(); }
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
