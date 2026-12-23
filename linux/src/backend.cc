#include "backend.h"

#include "pulse_audio_device_provider.h"
#include "pulse_audio_sources.h"
#include "randr_monitor_provider.h"
#include "restore_token_store.h"
#include "screen_cast_portal.h"
#include "stream_source.h"
#include "unsupported_backend.h"
#include "wayland_session_factory.h"
#include "x11_session_factory.h"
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

// What does not depend on the display server.
Backend CreateCommonBackend() {
  Backend backend = CreateUnsupportedBackend();
  backend.capabilities.audio = true;
  backend.audio_devices = std::make_shared<const PulseAudioDeviceProvider>();
  return backend;
}

AudioSourceFactory AudioSources(const Backend& backend) {
  return [devices = backend.audio_devices](const AudioCaptureOptions& options) {
    return CreatePulseAudioSources(options, *devices);
  };
}

Backend CreateX11Backend() {
  Backend backend = CreateCommonBackend();
  backend.capabilities.monitors = true;
  backend.capabilities.windows = true;
  backend.capabilities.regions = true;
  backend.monitors = std::make_shared<const RandrMonitorProvider>();
  backend.windows = std::make_shared<const X11WindowProvider>();
  X11SessionFactory factory(backend.monitors, AudioSources(backend));
  backend.session_factory = [factory](const RecordingOptions& options) {
    return factory.Create(options);
  };
  return backend;
}

Backend CreateWaylandBackend() {
  static constexpr char kNoLists[] =
      "An app cannot see the monitors and windows of a Wayland session. Use SystemPickerSource to "
      "let the user choose.";
  Backend backend = CreateCommonBackend();
  backend.capabilities.regions = true;
  backend.capabilities.system_picker = true;
  backend.monitors = std::make_shared<const UnsupportedMonitorProvider>(kNoLists);
  backend.windows = std::make_shared<const UnsupportedWindowProvider>(kNoLists);
  auto portal = std::make_shared<ScreenCastPortal>();
  backend.session_factory =
      [factory = WaylandSessionFactory(
           portal, std::make_shared<const PipeWireStreamSource>(),
           std::make_shared<FileRestoreTokenStore>(DefaultRestoreTokenPath()),
           AudioSources(backend))](
          const RecordingOptions& options) { return factory.Create(options); };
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
