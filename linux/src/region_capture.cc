#include "region_capture.h"

#include <algorithm>
#include <string>
#include <utility>

namespace desktop_screen_recorder {

RegionCapture::RegionCapture(std::unique_ptr<ICaptureSource> source, FrameRect region)
    : source_(std::move(source)), region_(region) {
  const VideoSize size = source_->size();
  // 64-bit sums: x + width must not wrap around.
  if (region.width >= 2 && region.height >= 2 && uint64_t{region.x} + region.width <= size.width &&
      uint64_t{region.y} + region.height <= size.height) {
    return;
  }
  throw RecorderErrorException(
      ErrorCode::kInvalidRegion,
      "The region " + std::to_string(region.width) + "x" + std::to_string(region.height) +
          " at (" + std::to_string(region.x) + ", " + std::to_string(region.y) +
          ") does not fit inside the monitor (" + std::to_string(size.width) + "x" +
          std::to_string(size.height) + ").");
}

void RegionCapture::Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) {
  source_->Start(
      [region = region_, on_frame = std::move(on_frame)](const CapturedFrame& frame) {
        const uint32_t x = std::min(region.x, frame.content.width);
        const uint32_t y = std::min(region.y, frame.content.height);
        CapturedFrame part = frame;
        part.content = {frame.content.x + x, frame.content.y + y,
                        std::min(region.width, frame.content.width - x),
                        std::min(region.height, frame.content.height - y)};
        if (part.content.width >= 2 && part.content.height >= 2) on_frame(part);
      },
      std::move(on_error), std::move(on_closed));
}

}  // namespace desktop_screen_recorder
