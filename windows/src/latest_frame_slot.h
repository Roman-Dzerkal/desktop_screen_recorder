#ifndef DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_
#define DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>

#include <chrono>
#include <condition_variable>
#include <mutex>

#include "capture_source.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// A copy of the latest frame. |content| is the valid top-left area of
// |texture|, which can be larger after a captured window shrank.
struct FrameSnapshot {
  ID3D11Texture2D* texture;  // Null if no frame has arrived yet.
  VideoSize content;
};

// Keeps a GPU copy of the most recent captured frame.
//
// This is a bounded queue of size one that keeps the newest frame: when the
// consumer is slower than the producer, older frames are dropped. One
// producer (capture thread) and one consumer (encoder thread). The textures
// grow when a captured window grows.
class LatestFrameSlot {
 public:
  // Throws RecorderErrorException if the textures cannot be created.
  LatestFrameSlot(winrt::com_ptr<ID3D11Device> device, uint32_t width,
                  uint32_t height);

  LatestFrameSlot(const LatestFrameSlot&) = delete;
  LatestFrameSlot& operator=(const LatestFrameSlot&) = delete;

  // Copies |frame| into the slot. Called from the capture callback.
  void Put(const CapturedFrame& frame);

  // Waits until the first frame arrives. Returns false on timeout.
  bool WaitForFirstFrame(std::chrono::milliseconds timeout);

  // Copies the latest frame into a texture owned by the consumer. The
  // texture stays valid until the next Snapshot() call.
  FrameSnapshot Snapshot();

 private:
  winrt::com_ptr<ID3D11Texture2D> CreateTexture(uint32_t width, uint32_t height) const;

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  uint32_t width_;   // Size of |latest_|; guarded by |mutex_|.
  uint32_t height_;
  winrt::com_ptr<ID3D11Texture2D> latest_;
  VideoSize content_{0, 0};
  // Touched only by the consumer, under |mutex_|.
  winrt::com_ptr<ID3D11Texture2D> snapshot_;
  uint32_t snapshot_width_ = 0;
  uint32_t snapshot_height_ = 0;

  std::mutex mutex_;
  std::condition_variable first_frame_;
  bool has_frame_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_
