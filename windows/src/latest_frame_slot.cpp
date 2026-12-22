#include "latest_frame_slot.h"

#include <algorithm>

#include "recorder_error.h"

namespace desktop_screen_recorder {

LatestFrameSlot::LatestFrameSlot(winrt::com_ptr<ID3D11Device> device,
                                 uint32_t width, uint32_t height)
    : device_(std::move(device)), width_(width), height_(height) {
  device_->GetImmediateContext(context_.put());
  latest_ = CreateTexture(width_, height_);
}

winrt::com_ptr<ID3D11Texture2D> LatestFrameSlot::CreateTexture(uint32_t width,
                                                               uint32_t height) const {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;

  winrt::com_ptr<ID3D11Texture2D> texture;
  const HRESULT hr = device_->CreateTexture2D(&desc, nullptr, texture.put());
  if (FAILED(hr)) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 "Failed to create a frame texture.", hr);
  }
  return texture;
}

void LatestFrameSlot::Put(const CapturedFrame& frame) {
  D3D11_TEXTURE2D_DESC source{};
  frame.texture->GetDesc(&source);
  // The content can be larger than the texture right after a window grew,
  // until the capture delivers frames of the new size.
  const uint32_t content_width = std::min(frame.width, source.Width);
  const uint32_t content_height = std::min(frame.height, source.Height);
  {
    std::lock_guard lock(mutex_);
    if (content_width > width_ || content_height > height_) {
      // A captured window grew: keep its whole content. Textures only grow,
      // so a window that is resized back and forth does not reallocate.
      width_ = std::max(width_, content_width);
      height_ = std::max(height_, content_height);
      latest_ = CreateTexture(width_, height_);
    }
    const D3D11_BOX box{0, 0, 0, content_width, content_height, 1};
    // GPU copy: commands on the immediate context run in order, so a later
    // Snapshot() sees this frame.
    context_->CopySubresourceRegion(latest_.get(), 0, 0, 0, 0, frame.texture, 0, &box);
    content_ = {content_width, content_height};
    has_frame_ = true;
  }
  first_frame_.notify_all();
}

bool LatestFrameSlot::WaitForFirstFrame(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  return first_frame_.wait_for(lock, timeout, [this] { return has_frame_; });
}

FrameSnapshot LatestFrameSlot::Snapshot() {
  std::lock_guard lock(mutex_);
  if (!has_frame_) return {nullptr, {0, 0}};
  if (!snapshot_ || snapshot_width_ != width_ || snapshot_height_ != height_) {
    snapshot_ = CreateTexture(width_, height_);
    snapshot_width_ = width_;
    snapshot_height_ = height_;
  }
  context_->CopyResource(snapshot_.get(), latest_.get());
  return {snapshot_.get(), content_};
}

}  // namespace desktop_screen_recorder
