#include "backend.h"

#include "sck_screen_capture_access.h"
#include "unsupported_backend.h"

namespace desktop_screen_recorder {

// Each capability is switched on with its implementation.
Backend CreateBackend() {
  Backend backend;
  backend.monitors = std::make_shared<const UnsupportedMonitorProvider>();
  backend.windows = std::make_shared<const UnsupportedWindowProvider>();
  backend.audio_devices = std::make_shared<const UnsupportedAudioDeviceProvider>();
  backend.screenshots = std::make_shared<UnsupportedScreenshotTaker>();
  backend.session_factory = CreateUnsupportedSession;
  backend.screen_capture_access = std::make_shared<SckScreenCaptureAccess>();
  return backend;
}

}  // namespace desktop_screen_recorder
