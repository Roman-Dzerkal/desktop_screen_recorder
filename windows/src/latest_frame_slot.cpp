#include "latest_frame_slot.h"

#include <algorithm>

#include "recorder_error.h"

namespace desktop_screen_recorder {

LatestFrameSlot::LatestFrameSlot(winrt::com_ptr<ID3D11Device> device,
                                 uint32_t width, uint32_t height)
    : device_(std::move(device)), width_(width), height_(height) {
  device_->GetImmediateContext(context_.put());
  latest_ = CreateTexture();
  snapshot_ = CreateTexture();
}

winrt::com_ptr<ID3D11Texture2D> LatestFrameSlot::CreateTexture() const {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width_;
  desc.Height = height_;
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
  const D3D11_BOX box{0, 0, 0, std::min(width_, source.Width),
                      std::min(height_, source.Height), 1};
  {
    std::lock_guard lock(mutex_);
    // GPU copy: commands on the immediate context run in order, so a later
    // Snapshot() sees this frame.
    context_->CopySubresourceRegion(latest_.get(), 0, 0, 0, 0, frame.texture,
                                    0, &box);
    has_frame_ = true;
  }
  first_frame_.notify_all();
}

bool LatestFrameSlot::WaitForFirstFrame(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  return first_frame_.wait_for(lock, timeout, [this] { return has_frame_; });
}

ID3D11Texture2D* LatestFrameSlot::Snapshot() {
  std::lock_guard lock(mutex_);
  if (!has_frame_) return nullptr;
  context_->CopyResource(snapshot_.get(), latest_.get());
  return snapshot_.get();
}

}  // namespace desktop_screen_recorder
