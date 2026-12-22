#include "x11_session_factory.h"

#include <utility>
#include <variant>

#include "gst_frame_converter.h"
#include "linux_recording_session.h"
#include "openh264_encoder.h"
#include "randr_monitor_provider.h"
#include "x11_monitor_capture.h"

namespace desktop_screen_recorder {

namespace {

[[noreturn]] void ThrowNotImplemented(const char* what) {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                               std::string(what) + " is not implemented on Linux yet.");
}

}  // namespace

X11SessionFactory::X11SessionFactory(std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<IRecordingSession> X11SessionFactory::Create(
    const RecordingOptions& options) const {
  if (options.audio) ThrowNotImplemented("Recording audio");
  auto capture = std::visit(
      [&](const auto& target) { return CreateCapture(options, target); }, options.source);
  const VideoSize source = capture->size();
  auto processor = std::make_unique<GstFrameConverter>(
      FitResolution(source.width, source.height, options.resolution));
  return std::make_unique<LinuxRecordingSession>(std::move(capture), std::move(processor),
                                                 std::make_unique<OpenH264Encoder>());
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(
    const RecordingOptions& options, const MonitorTarget& target) const {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, target.monitor_id);
  return std::make_unique<X11MonitorCapture>(
      monitor, [id = monitor.id] { return FindRandrMonitor(id); }, options.fps,
      options.show_cursor);
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(const RecordingOptions&,
                                                                 const WindowTarget&) const {
  ThrowNotImplemented("Recording a window");
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(const RecordingOptions&,
                                                                 const RegionTarget&) const {
  ThrowNotImplemented("Recording a region");
}

std::unique_ptr<ICaptureSource> X11SessionFactory::CreateCapture(const RecordingOptions&,
                                                                 const SystemPickerTarget&) const {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                               "The system picker is available only in a Wayland session.");
}

}  // namespace desktop_screen_recorder
