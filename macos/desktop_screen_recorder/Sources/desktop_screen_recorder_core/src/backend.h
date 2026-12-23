#ifndef DESKTOP_SCREEN_RECORDER_BACKEND_H_
#define DESKTOP_SCREEN_RECORDER_BACKEND_H_

#include <functional>
#include <memory>

#include "audio_device_provider.h"
#include "capabilities.h"
#include "monitor_provider.h"
#include "recorder_controller.h"
#include "screen_capture_access.h"
#include "screenshot.h"
#include "window_provider.h"

namespace desktop_screen_recorder {

// The implementations the plugin works with.
struct Backend {
  Capabilities capabilities;
  std::shared_ptr<const IMonitorProvider> monitors;
  std::shared_ptr<const IWindowProvider> windows;
  std::shared_ptr<const IAudioDeviceProvider> audio_devices;
  std::shared_ptr<IScreenshotTaker> screenshots;
  RecorderController::SessionFactory session_factory;
  std::shared_ptr<IScreenCaptureAccess> screen_capture_access;
  // Ends a call that waits for the user or for the UI thread. May be empty.
  std::function<void()> cancel_waiting;
};

// The macOS implementations. Call it on the UI thread.
Backend CreateBackend();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_BACKEND_H_
