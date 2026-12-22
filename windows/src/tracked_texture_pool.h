#ifndef DESKTOP_SCREEN_RECORDER_TRACKED_TEXTURE_POOL_H_
#define DESKTOP_SCREEN_RECORDER_TRACKED_TEXTURE_POOL_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>
#include <mfidl.h>

#include <winrt/base.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

namespace desktop_screen_recorder {

// A fixed set of GPU textures handed to an encoder in Media Foundation
// samples. A texture is free again once the encoder has released the last
// reference to its sample (IMFTrackedSample), so frames are never copied to
// system memory and a texture is never overwritten while it is being encoded.
class TrackedTexturePool {
 public:
  // Creates |count| textures of |width| x |height| in |format|.
  // Throws RecorderErrorException(kEncoderUnavailable).
  TrackedTexturePool(ID3D11Device* device, uint32_t width, uint32_t height, DXGI_FORMAT format,
                     size_t count);

  TrackedTexturePool(const TrackedTexturePool&) = delete;
  TrackedTexturePool& operator=(const TrackedTexturePool&) = delete;

  // Waits up to |timeout| for a free texture and marks it taken. Returns its
  // index. Throws RecorderErrorException(kRecordingFailed) on timeout.
  size_t Acquire(std::chrono::milliseconds timeout);

  ID3D11Texture2D* texture(size_t index) const { return slots_[index].texture.get(); }

  // A sample carrying texture |index|; the texture is free again when the
  // last reference to the sample is gone. Call once per Acquire().
  // Throws RecorderErrorException(kRecordingFailed).
  winrt::com_ptr<IMFSample> CreateSample(size_t index, int64_t time_hns, int64_t duration_hns);

  size_t size() const { return slots_.size(); }

 private:
  winrt::com_ptr<IMFSample> CreateTrackedSample(size_t index, int64_t time_hns,
                                                int64_t duration_hns);

  struct Slot {
    winrt::com_ptr<ID3D11Texture2D> texture;
    // Shared with the sample's callback, which may outlive the pool.
    std::shared_ptr<std::atomic<bool>> busy;
    winrt::com_ptr<IMFAsyncCallback> release;
  };
  std::vector<Slot> slots_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TRACKED_TEXTURE_POOL_H_
