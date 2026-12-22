#include "session_factory.h"

#include <string>
#include <variant>

#include "d3d11_device.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "resolution_policy.h"
#include "video_processor_scaler.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

WgcSessionFactory::WgcSessionFactory(
    std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<IRecordingSession> WgcSessionFactory::Create(
    const RecordingOptions& options) {
  auto device = Device();
  const CaptureOptions capture_options{options.show_cursor, options.show_border};
  CapturePlan plan = std::visit(
      [&](const auto& target) { return Plan(target, device, capture_options); }, options.source);
  auto processor = CreateProcessor(device, plan, options.resolution);
  // Software H.264 unless the caller opts in: the NVIDIA hardware encoder MFT
  // leaked ~7 OS handles per recording in the stress test, while the software
  // encoder leaks none. Software costs more CPU (about one core at 1080p60).
  return std::make_unique<RecordingSession>(
      std::move(plan.capture), std::make_unique<MfVideoEncoder>(device, options.hardware_encoder),
      device, std::move(processor));
}

WgcSessionFactory::CapturePlan WgcSessionFactory::Plan(
    const MonitorTarget& target, winrt::com_ptr<ID3D11Device> device,
    const CaptureOptions& options) {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, target.monitor_id);
  return {WgcCapture::ForItem(std::move(device), Item(monitor), options), std::nullopt};
}

WgcSessionFactory::CapturePlan WgcSessionFactory::Plan(const WindowTarget& target,
                                                       winrt::com_ptr<ID3D11Device> device,
                                                       const CaptureOptions& options) {
  CapturePlan plan{WgcCapture::ForItem(std::move(device), Item(target.window), options, target.window),
                   std::nullopt, /*resizable=*/true};
  if (plan.capture->width() < 2 || plan.capture->height() < 2) {
    throw RecorderErrorException(ErrorCode::kWindowNotFound,
                                 "The window has no visible content to record.");
  }
  return plan;
}

WgcSessionFactory::CapturePlan WgcSessionFactory::Plan(
    const RegionTarget& target, winrt::com_ptr<ID3D11Device> device,
    const CaptureOptions& options) {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, target.monitor_id);
  const FrameRect& rect = target.rect;
  // 64-bit sums: x + width must not wrap around.
  if (rect.width < 2 || rect.height < 2 ||
      uint64_t{rect.x} + rect.width > static_cast<uint64_t>(monitor.width) ||
      uint64_t{rect.y} + rect.height > static_cast<uint64_t>(monitor.height)) {
    throw RecorderErrorException(
        ErrorCode::kInvalidRegion,
        "The region " + std::to_string(rect.width) + "x" + std::to_string(rect.height) + " at (" +
            std::to_string(rect.x) + ", " + std::to_string(rect.y) +
            ") does not fit inside the monitor (" + std::to_string(monitor.width) + "x" +
            std::to_string(monitor.height) + ").");
  }
  return {WgcCapture::ForItem(std::move(device), Item(monitor), options), rect};
}

std::unique_ptr<IFrameProcessor> WgcSessionFactory::CreateProcessor(
    winrt::com_ptr<ID3D11Device> device, const CapturePlan& plan, VideoResolution resolution) {
  const VideoSize capture{plan.capture->width(), plan.capture->height()};
  const std::optional<FrameRect>& crop = plan.crop;
  const VideoSize content = crop ? VideoSize{crop->width, crop->height} : capture;
  const VideoSize output = FitResolution(content.width, content.height, resolution);
  const bool whole_frame =
      !crop || (crop->x == 0 && crop->y == 0 && crop->width == capture.width &&
                crop->height == capture.height);
  if (!plan.resizable && whole_frame && output.width == capture.width && output.height == capture.height) {
    return std::make_unique<PassthroughProcessor>(output);
  }
  return std::make_unique<VideoProcessorScaler>(std::move(device), output, crop);
}

winrt::com_ptr<ID3D11Device> WgcSessionFactory::Device() {
  // Recreate after a GPU reset or driver update ("device removed").
  if (!device_ || device_->GetDeviceRemovedReason() != S_OK) {
    device_ = CreateD3D11Device();
  }
  return device_;
}

winrt::Windows::Graphics::Capture::GraphicsCaptureItem WgcSessionFactory::Item(
    const MonitorInfo& monitor) {
  // A different handle for the same device name means the display layout
  // changed and the old item may capture nothing.
  auto it = items_.find(monitor.id);
  if (it == items_.end() || it->second.monitor != monitor.handle) {
    auto item = WgcCapture::CreateItemForMonitor(monitor.handle);
    it = items_.insert_or_assign(monitor.id, CachedItem{monitor.handle, item}).first;
  }
  return it->second.item;
}

winrt::Windows::Graphics::Capture::GraphicsCaptureItem WgcSessionFactory::Item(HWND window) {
  for (auto it = window_items_.begin(); it != window_items_.end();) {
    it = IsWindow(it->first) ? std::next(it) : window_items_.erase(it);
  }
  auto it = window_items_.find(window);
  if (it == window_items_.end()) {
    it = window_items_.emplace(window, WgcCapture::CreateItemForWindow(window)).first;
  }
  return it->second;
}

}  // namespace desktop_screen_recorder
