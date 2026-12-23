#include "backend.h"

#include "av_audio_device_provider.h"
#include "cg_monitor_provider.h"
#include "pasteboard_clipboard.h"
#include "sck_frame_grabber.h"
#include "screenshot_service.h"
#include "mac_audio_sources.h"
#include "sck_screen_capture_access.h"
#include "sck_session_factory.h"
#include "sck_system_picker.h"
#include "sck_window_provider.h"
#include "unsupported_backend.h"

namespace desktop_screen_recorder {

// Each capability is switched on with its implementation.
Backend CreateBackend() {
  Backend backend;
  backend.capabilities.monitors = true;
  backend.capabilities.windows = true;
  backend.capabilities.regions = true;
  backend.capabilities.system_picker = true;
  backend.capabilities.audio = true;
  backend.capabilities.screenshots = true;
  // Every Mac that runs macOS 14 has a hardware H.264 encoder; VideoToolbox
  // falls back to software where it is not available.
  backend.capabilities.hardware_encoder = true;
  auto monitors = std::make_shared<const CgMonitorProvider>();
  backend.monitors = monitors;
  backend.windows = std::make_shared<const SckWindowProvider>();
  auto audio_devices = std::make_shared<const AvAudioDeviceProvider>();
  backend.audio_devices = audio_devices;
  auto picker = std::make_shared<RememberingPicker>(std::make_unique<SckSystemPicker>(),
                                                    IsFilterCapturable);
  auto audio_sources = [audio_devices](const AudioCaptureOptions& options) {
    return CreateMacAudioSources(options, *audio_devices, MacAudioSourceMakers());
  };
  backend.screenshots = std::make_shared<ScreenshotService>(
      std::make_unique<SckFrameGrabber>(SckContentPlanner(monitors, picker)),
      std::make_shared<PasteboardClipboard>());
  backend.session_factory = [sessions = SckSessionFactory(monitors, picker, audio_sources)](
                                const RecordingOptions& options) { return sessions.Create(options); };
  backend.screen_capture_access = std::make_shared<SckScreenCaptureAccess>();
  // Closing the app while the dialog is open must not wait for the user.
  backend.cancel_waiting = [picker] { picker->Cancel(); };
  return backend;
}

}  // namespace desktop_screen_recorder
