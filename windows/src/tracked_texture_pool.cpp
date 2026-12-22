#include "tracked_texture_pool.h"

#include <mfapi.h>

#include <thread>

#include "hresult_errors.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// Marks its slot free when the sample that carried the slot's texture is
// released by everyone.
struct SlotRelease : winrt::implements<SlotRelease, IMFAsyncCallback> {
  explicit SlotRelease(std::shared_ptr<std::atomic<bool>> busy) : busy_(std::move(busy)) {}
  HRESULT __stdcall GetParameters(DWORD*, DWORD*) noexcept override { return E_NOTIMPL; }
  HRESULT __stdcall Invoke(IMFAsyncResult*) noexcept override {
    busy_->store(false);
    return S_OK;
  }
  std::shared_ptr<std::atomic<bool>> busy_;
};

}  // namespace

TrackedTexturePool::TrackedTexturePool(ID3D11Device* device, uint32_t width, uint32_t height,
                                       DXGI_FORMAT format, size_t count) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = format;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
  for (size_t i = 0; i < count; ++i) {
    Slot slot;
    CheckHresult(device->CreateTexture2D(&desc, nullptr, slot.texture.put()),
                 ErrorCode::kEncoderUnavailable, "Failed to create an encoder input texture");
    slot.busy = std::make_shared<std::atomic<bool>>(false);
    slot.release = winrt::make<SlotRelease>(slot.busy);
    slots_.push_back(std::move(slot));
  }
}

size_t TrackedTexturePool::Acquire(std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (true) {
    for (size_t i = 0; i < slots_.size(); ++i) {
      bool expected = false;
      if (slots_[i].busy->compare_exchange_strong(expected, true)) return i;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                   "The hardware encoder did not release its input textures.");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

winrt::com_ptr<IMFSample> TrackedTexturePool::CreateSample(size_t index, int64_t time_hns,
                                                           int64_t duration_hns) {
  try {
    return CreateTrackedSample(index, time_hns, duration_hns);
  } catch (...) {
    slots_[index].busy->store(false);  // The callback will never run.
    throw;
  }
}

winrt::com_ptr<IMFSample> TrackedTexturePool::CreateTrackedSample(size_t index, int64_t time_hns,
                                                                  int64_t duration_hns) {
  winrt::com_ptr<IMFTrackedSample> tracked;
  CheckHresult(MFCreateTrackedSample(tracked.put()), ErrorCode::kRecordingFailed,
               "Failed to create a tracked sample");
  auto sample = tracked.as<IMFSample>();
  // A new buffer per sample: a buffer kept by us would hold the sample, and
  // the release callback would never run.
  winrt::com_ptr<IMFMediaBuffer> buffer;
  CheckHresult(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D), slots_[index].texture.get(),
                                         0, FALSE, buffer.put()),
               ErrorCode::kRecordingFailed, "Failed to wrap a texture in a buffer");
  DWORD length = 0;
  CheckHresult(buffer.as<IMF2DBuffer>()->GetContiguousLength(&length),
               ErrorCode::kRecordingFailed, "Failed to get the texture buffer length");
  CheckHresult(buffer->SetCurrentLength(length), ErrorCode::kRecordingFailed,
               "Failed to set the texture buffer length");
  CheckHresult(sample->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
               "Failed to add a buffer to the sample");
  CheckHresult(sample->SetSampleTime(time_hns), ErrorCode::kRecordingFailed,
               "Failed to set the sample time");
  CheckHresult(sample->SetSampleDuration(duration_hns), ErrorCode::kRecordingFailed,
               "Failed to set the sample duration");
  CheckHresult(tracked->SetAllocator(slots_[index].release.get(), nullptr),
               ErrorCode::kRecordingFailed, "Failed to track the sample");
  return sample;
}

}  // namespace desktop_screen_recorder
