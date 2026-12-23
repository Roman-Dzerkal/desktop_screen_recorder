#include "x11_session_factory.h"

#include <utility>
#include <variant>

#include "polled_capture.h"
#include "randr_monitor_provider.h"
#include "region_capture.h"
#include "x11_monitor_source.h"
#include "x11_window_source.h"

namespace desktop_screen_recorder {

namespace {

std::unique_ptr<ICaptureSource> CaptureMonitor(const RecordingOptions& options,
                                               const MonitorInfo& monitor) {
  return std::make_unique<PolledCapture>(
      std::make_unique<X11MonitorSource>(
          monitor, [id = monitor.id] { return FindRandrMonitor(id); }, options.show_cursor),
      options.fps);
}

}  // namespace

X11SessionFactory::X11SessionFactory(std::shared_ptr<const IMonitorProvider> monitors,
                                     AudioSourceFactory audio)
    : monitors_(std::move(monitors)), audio_(std::move(audio)) {}

std::unique_ptr<IRecordingSession> X11SessionFactory::Create(
    const RecordingOptions& options) const {
  SessionAudio audio = BuildAudio(options, audio_);
  return BuildSession(
      std::visit([&](const auto& target) { return CreateCapture(options, target); },
                 options.source),
      std::move(audio), options);
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(
    const RecordingOptions& options, const MonitorTarget& target) const {
  return CaptureMonitor(options, ResolveMonitor(*monitors_, target.monitor_id));
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(
    const RecordingOptions& options, const WindowTarget& target) const {
  return std::make_unique<PolledCapture>(
      std::make_unique<X11WindowSource>(target.window, options.show_cursor), options.fps);
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(
    const RecordingOptions& options, const RegionTarget& target) const {
  return std::make_unique<RegionCapture>(
      CaptureMonitor(options, ResolveMonitor(*monitors_, target.monitor_id)), target.rect);
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(const RecordingOptions&,
                                                                 const SystemPickerTarget&) const {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                               "The system picker is available only in a Wayland session.");
}

}  // namespace desktop_screen_recorder
