#ifndef DESKTOP_SCREEN_RECORDER_BACKEND_H_
#define DESKTOP_SCREEN_RECORDER_BACKEND_H_

#include <memory>

#include "audio_device_provider.h"
#include "display_server.h"
#include "monitor_provider.h"
#include "recorder_controller.h"
#include "screenshot.h"
#include "window_provider.h"

namespace desktop_screen_recorder {

// The implementations the plugin works with.
struct Backend {
  std::shared_ptr<const IMonitorProvider> monitors;
  std::shared_ptr<const IWindowProvider> windows;
  std::shared_ptr<const IAudioDeviceProvider> audio_devices;
  std::shared_ptr<IScreenshotTaker> screenshots;
  RecorderController::SessionFactory session_factory;
};

// Chooses them for the display server.
Backend CreateBackend(DisplayServer server);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_BACKEND_H_
