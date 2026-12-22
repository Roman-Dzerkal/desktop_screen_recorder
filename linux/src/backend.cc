#include "backend.h"

#include "randr_monitor_provider.h"
#include "unsupported_backend.h"
#include "x11_session_factory.h"

namespace desktop_screen_recorder {

namespace {

Backend CreateUnsupportedBackend() {
  return {std::make_shared<const UnsupportedMonitorProvider>(),
          std::make_shared<const UnsupportedWindowProvider>(),
          std::make_shared<const UnsupportedAudioDeviceProvider>(),
          std::make_shared<UnsupportedScreenshotTaker>(), CreateUnsupportedSession};
}

Backend CreateX11Backend() {
  Backend backend = CreateUnsupportedBackend();
  backend.monitors = std::make_shared<const RandrMonitorProvider>();
  backend.session_factory = [factory = X11SessionFactory(backend.monitors)](
                                const RecordingOptions& options) { return factory.Create(options); };
  return backend;
}

}  // namespace

Backend CreateBackend(DisplayServer server) {
  switch (server) {
    case DisplayServer::kX11: return CreateX11Backend();
    case DisplayServer::kWayland: return CreateUnsupportedBackend();
  }
  return CreateUnsupportedBackend();
}

}  // namespace desktop_screen_recorder
