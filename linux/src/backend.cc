#include "backend.h"

#include <utility>

#include "linux_session_factory.h"
#include "pulse_audio_device_provider.h"
#include "pulse_audio_sources.h"
#include "randr_monitor_provider.h"
#include "restore_token_store.h"
#include "screen_cast_portal.h"
#include "stream_source.h"
#include "unsupported_backend.h"
#include "wayland_capture_factory.h"
#include "x11_capture_factory.h"
#include "x11_window_provider.h"

namespace desktop_screen_recorder {

namespace {

Backend CreateUnsupportedBackend() {
  Backend backend;
  backend.monitors = std::make_shared<const UnsupportedMonitorProvider>();
  backend.windows = std::make_shared<const UnsupportedWindowProvider>();
  backend.audio_devices = std::make_shared<const UnsupportedAudioDeviceProvider>();
  backend.screenshots = std::make_shared<UnsupportedScreenshotTaker>();
  backend.session_factory = CreateUnsupportedSession;
  return backend;
}

// Everything that follows from how the display server is captured.
Backend CreateCaptureBackend(std::shared_ptr<const ICaptureFactory> captures) {
  Backend backend = CreateUnsupportedBackend();
  backend.capabilities.regions = true;
  backend.capabilities.audio = true;
  backend.audio_devices = std::make_shared<const PulseAudioDeviceProvider>();
  auto audio = [devices = backend.audio_devices](const AudioCaptureOptions& options) {
    return CreatePulseAudioSources(options, *devices);
  };
  LinuxSessionFactory sessions(captures, std::move(audio));
  backend.session_factory = [sessions = std::move(sessions)](const RecordingOptions& options) {
    return sessions.Create(options);
  };
  return backend;
}

Backend CreateX11Backend() {
  auto monitors = std::make_shared<const RandrMonitorProvider>();
  Backend backend = CreateCaptureBackend(std::make_shared<const X11CaptureFactory>(monitors));
  backend.capabilities.monitors = true;
  backend.capabilities.windows = true;
  backend.monitors = std::move(monitors);
  backend.windows = std::make_shared<const X11WindowProvider>();
  return backend;
}

Backend CreateWaylandBackend() {
  static constexpr char kNoLists[] =
      "An app cannot see the monitors and windows of a Wayland session. Use SystemPickerSource to "
      "let the user choose.";
  auto portal = std::make_shared<ScreenCastPortal>();
  Backend backend = CreateCaptureBackend(
      std::make_shared<const WaylandCaptureFactory>(
          portal, std::make_shared<const PipeWireStreamSource>(),
          std::make_shared<FileRestoreTokenStore>(DefaultRestoreTokenPath())));
  backend.capabilities.system_picker = true;
  backend.monitors = std::make_shared<const UnsupportedMonitorProvider>(kNoLists);
  backend.windows = std::make_shared<const UnsupportedWindowProvider>(kNoLists);
  backend.cancel_selection = [portal] { portal->Cancel(); };
  return backend;
}

}  // namespace

Backend CreateBackend(DisplayServer server) {
  switch (server) {
    case DisplayServer::kX11: return CreateX11Backend();
    case DisplayServer::kWayland: return CreateWaylandBackend();
  }
  return CreateUnsupportedBackend();
}

}  // namespace desktop_screen_recorder
