#include "x11_capture_factory.h"

#include <utility>
#include <variant>

#include "polled_capture.h"
#include "randr_monitor_provider.h"
#include "region_capture.h"
#include "x11_monitor_source.h"
#include "x11_window_source.h"

namespace desktop_screen_recorder {

X11CaptureFactory::X11CaptureFactory(std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<ICaptureSource> X11CaptureFactory::Create(const CaptureTarget& target,
                                                          const CaptureOptions& options) const {
  return std::visit([&](const auto& chosen) { return CreateFor(chosen, options); }, target);
}

std::unique_ptr<ICaptureSource> X11CaptureFactory::CreateFor(const MonitorTarget& target,
                                                             const CaptureOptions& options) const {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, target.monitor_id);
  return std::make_unique<PolledCapture>(
      std::make_unique<X11MonitorSource>(
          monitor, [id = monitor.id] { return FindRandrMonitor(id); }, options.show_cursor),
      options.fps);
}

std::unique_ptr<ICaptureSource> X11CaptureFactory::CreateFor(const WindowTarget& target,
                                                             const CaptureOptions& options) const {
  return std::make_unique<PolledCapture>(
      std::make_unique<X11WindowSource>(target.window, options.show_cursor), options.fps);
}

std::unique_ptr<ICaptureSource> X11CaptureFactory::CreateFor(const RegionTarget& target,
                                                             const CaptureOptions& options) const {
  return std::make_unique<RegionCapture>(CreateFor(MonitorTarget{target.monitor_id}, options),
                                         target.rect);
}

std::unique_ptr<ICaptureSource> X11CaptureFactory::CreateFor(const SystemPickerTarget&,
                                                             const CaptureOptions&) const {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                               "The system picker is available only in a Wayland session.");
}

}  // namespace desktop_screen_recorder
