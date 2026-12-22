#include "wgc_frame_grabber.h"

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <optional>
#include <variant>

#include "error_from_exception.h"

namespace desktop_screen_recorder {

namespace {

// Copies the top-left |size| of |texture| into CPU memory.
BgraImage ReadBack(ID3D11Device* device, ID3D11Texture2D* texture, VideoSize size) {
  D3D11_TEXTURE2D_DESC source_desc;
  texture->GetDesc(&source_desc);
  const uint32_t width = std::min(size.width, source_desc.Width);
  const uint32_t height = std::min(size.height, source_desc.Height);

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  winrt::com_ptr<ID3D11Texture2D> staging;
  winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));

  winrt::com_ptr<ID3D11DeviceContext> context;
  device->GetImmediateContext(context.put());
  const D3D11_BOX box{0, 0, 0, width, height, 1};
  context->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, texture, 0, &box);

  D3D11_MAPPED_SUBRESOURCE mapped;
  winrt::check_hresult(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
  BgraImage image{width, height, std::vector<uint8_t>(size_t{width} * height * 4)};
  for (uint32_t y = 0; y < height; ++y) {
    const auto* row = static_cast<const uint8_t*>(mapped.pData) + size_t{y} * mapped.RowPitch;
    uint8_t* out = image.pixels.data() + size_t{y} * image.stride();
    std::memcpy(out, row, image.stride());
    // Captured windows can carry transparency; screenshots are opaque.
    for (uint32_t x = 0; x < width; ++x) out[x * 4 + 3] = 255;
  }
  context->Unmap(staging.get(), 0);
  return image;
}

ErrorCode ClosedErrorCode(const CaptureTarget& target) {
  return std::holds_alternative<WindowTarget>(target) ? ErrorCode::kWindowNotFound
                                                      : ErrorCode::kMonitorNotFound;
}

}  // namespace

WgcFrameGrabber::WgcFrameGrabber(std::shared_ptr<CapturePlanner> planner,
                                 std::chrono::milliseconds timeout)
    : planner_(std::move(planner)), timeout_(timeout) {}

BgraImage WgcFrameGrabber::Grab(const CaptureTarget& target, bool show_cursor,
                                VideoResolution resolution) {
  if (const auto* window = std::get_if<WindowTarget>(&target);
      window && IsWindow(window->window) && IsIconic(window->window)) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "A minimized window cannot be captured.");
  }
  auto device = planner_->Device();
  // The yellow border is hidden when the OS allows it; a screenshot is over
  // before the user would notice it anyway.
  CapturePlan plan = planner_->Plan(target, CaptureOptions{show_cursor, /*show_border=*/false});
  auto processor = CreateFrameProcessor(device, plan, resolution);

  std::mutex mutex;
  std::condition_variable finished;
  bool taken = false;  // A frame is being or has been processed.
  bool done = false;
  std::optional<BgraImage> image;
  std::optional<RecorderError> error;
  auto finish = [&](std::optional<RecorderError> failure) {
    std::lock_guard lock(mutex);
    if (done) return;
    if (failure) error = std::move(failure);
    done = true;
    finished.notify_all();
  };

  plan.capture->Start(
      [&](const CapturedFrame& frame) {
        {
          std::lock_guard lock(mutex);
          if (taken || done) return;
          taken = true;
        }
        std::optional<RecorderError> failure;
        try {
          ID3D11Texture2D* output = processor->Process(frame.texture, {frame.width, frame.height});
          BgraImage result = ReadBack(device.get(), output, processor->output_size());
          std::lock_guard lock(mutex);
          image = std::move(result);
        } catch (...) {
          failure = ErrorFromCurrentException(ErrorCode::kCaptureUnavailable);
        }
        finish(std::move(failure));
      },
      [&](const RecorderError& e) { finish(e); },
      [&] {
        finish(RecorderError{ClosedErrorCode(target), "The captured source went away.",
                             std::nullopt});
      });

  {
    std::unique_lock lock(mutex);
    if (!finished.wait_for(lock, timeout_, [&] { return done; })) {
      done = true;  // Late frames are ignored.
      error = RecorderError{ErrorCode::kCaptureUnavailable,
                            "No frame was captured in time.", std::nullopt};
    }
  }
  plan.capture->Stop();  // No handler runs after this.
  if (error) throw RecorderErrorException(*error);
  if (!image) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable, "No frame was captured.");
  }
  return std::move(*image);
}

}  // namespace desktop_screen_recorder
