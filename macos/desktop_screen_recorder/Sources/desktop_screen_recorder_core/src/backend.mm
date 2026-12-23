#include "backend.h"

#include "cg_monitor_provider.h"
#include "sck_screen_capture_access.h"
#include "sck_session_factory.h"
#include "unsupported_backend.h"

namespace desktop_screen_recorder {

// Each capability is switched on with its implementation.
Backend CreateBackend() {
  Backend backend;
  backend.capabilities.monitors = true;
  // Every Mac that runs macOS 14 has a hardware H.264 encoder; VideoToolbox
  // falls back to software where it is not available.
  backend.capabilities.hardware_encoder = true;
  auto monitors = std::make_shared<const CgMonitorProvider>();
  backend.monitors = monitors;
  backend.windows = std::make_shared<const UnsupportedWindowProvider>();
  backend.audio_devices = std::make_shared<const UnsupportedAudioDeviceProvider>();
  backend.screenshots = std::make_shared<UnsupportedScreenshotTaker>();
  backend.session_factory = [sessions = SckSessionFactory(monitors)](
                                const RecordingOptions& options) { return sessions.Create(options); };
  backend.screen_capture_access = std::make_shared<SckScreenCaptureAccess>();
  return backend;
}

}  // namespace desktop_screen_recorder
