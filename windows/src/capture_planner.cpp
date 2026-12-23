#include "capture_planner.h"

#include <cstdint>
#include <string>
#include <variant>

#include "d3d11_device.h"
#include "video_processor_scaler.h"

namespace desktop_screen_recorder {

CapturePlanner::CapturePlanner(std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

winrt::com_ptr<ID3D11Device> CapturePlanner::Device() {
  if (!device_ || device_->GetDeviceRemovedReason() != S_OK) {
    device_ = CreateD3D11Device();
  }
  return device_;
}

CapturePlan CapturePlanner::Plan(const CaptureTarget& target, const CaptureOptions& options) {
  return std::visit([&](const auto& t) { return Plan(t, options); }, target);
}

CapturePlan CapturePlanner::Plan(const MonitorTarget& target, const CaptureOptions& options) {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, target.monitor_id);
  return {WgcCapture::ForItem(Device(), Item(monitor), options), std::nullopt};
}

CapturePlan CapturePlanner::Plan(const WindowTarget& target, const CaptureOptions& options) {
  CapturePlan plan{WgcCapture::ForItem(Device(), Item(target.window), options, target.window),
                   std::nullopt, /*resizable=*/true};
  if (plan.capture->width() < 2 || plan.capture->height() < 2) {
    throw RecorderErrorException(ErrorCode::kWindowNotFound,
                                 "The window has no visible content to capture.");
  }
  return plan;
}

CapturePlan CapturePlanner::Plan(const RegionTarget& target, const CaptureOptions& options) {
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
  return {WgcCapture::ForItem(Device(), Item(monitor), options), rect};
}

CapturePlan CapturePlanner::Plan(const SystemPickerTarget&, const CaptureOptions&) {
  throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                               "The system picker is not available on Windows.");
}

winrt::Windows::Graphics::Capture::GraphicsCaptureItem CapturePlanner::Item(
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

winrt::Windows::Graphics::Capture::GraphicsCaptureItem CapturePlanner::Item(HWND window) {
  for (auto it = window_items_.begin(); it != window_items_.end();) {
    it = IsWindow(it->first) ? std::next(it) : window_items_.erase(it);
  }
  auto it = window_items_.find(window);
  if (it == window_items_.end()) {
    it = window_items_.emplace(window, WgcCapture::CreateItemForWindow(window)).first;
  }
  return it->second;
}

std::unique_ptr<IFrameProcessor> CreateFrameProcessor(winrt::com_ptr<ID3D11Device> device,
                                                      const CapturePlan& plan,
                                                      VideoResolution resolution,
                                                      PixelFormat format) {
  const VideoSize capture{plan.capture->width(), plan.capture->height()};
  const std::optional<FrameRect>& crop = plan.crop;
  const VideoSize content = crop ? VideoSize{crop->width, crop->height} : capture;
  const VideoSize output = FitResolution(content.width, content.height, resolution);
  const bool whole_frame =
      !crop || (crop->x == 0 && crop->y == 0 && crop->width == capture.width &&
                crop->height == capture.height);
  if (format == PixelFormat::kBgra && !plan.resizable && whole_frame &&
      output.width == capture.width &&
      output.height == capture.height) {
    return std::make_unique<PassthroughProcessor>(output);
  }
  return std::make_unique<VideoProcessorScaler>(std::move(device), output, crop, format);
}

}  // namespace desktop_screen_recorder
