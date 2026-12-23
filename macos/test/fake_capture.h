#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_CAPTURE_H_

#import <CoreVideo/CoreVideo.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "src/capture_source.h"
#include "src/cf_ptr.h"
#include "src/media_encoder.h"

namespace desktop_screen_recorder {
namespace test {

// An NV12 frame (BT.709 studio range) of one color.
inline CfPtr<CVPixelBufferRef> MakeNv12Frame(size_t width, size_t height, uint8_t y = 128,
                                             uint8_t cb = 128, uint8_t cr = 128) {
  CVPixelBufferRef pixels = nullptr;
  NSDictionary* attributes = @{(id)kCVPixelBufferIOSurfacePropertiesKey : @{}};
  CVPixelBufferCreate(nullptr, width, height, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                      (__bridge CFDictionaryRef)attributes, &pixels);
  CVPixelBufferLockBaseAddress(pixels, 0);
  for (size_t row = 0; row < height; ++row) {
    memset(static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 0)) +
               row * CVPixelBufferGetBytesPerRowOfPlane(pixels, 0),
           y, width);
  }
  for (size_t row = 0; row < height / 2; ++row) {
    auto* line = static_cast<uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 1)) +
                 row * CVPixelBufferGetBytesPerRowOfPlane(pixels, 1);
    for (size_t x = 0; x < width / 2; ++x) {
      line[2 * x] = cb;
      line[2 * x + 1] = cr;
    }
  }
  CVPixelBufferUnlockBaseAddress(pixels, 0);
  CVBufferSetAttachment(pixels, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2,
                        kCVAttachmentMode_ShouldPropagate);
  CVBufferSetAttachment(pixels, kCVImageBufferColorPrimariesKey,
                        kCVImageBufferColorPrimaries_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
  CVBufferSetAttachment(pixels, kCVImageBufferTransferFunctionKey,
                        kCVImageBufferTransferFunction_ITU_R_709_2,
                        kCVAttachmentMode_ShouldPropagate);
  return CfPtr<CVPixelBufferRef>::Adopt(pixels);
}

// Outlives the source it is used in.
struct FakeCaptureControl {
  ICaptureSource::FrameHandler on_frame;
  ICaptureSource::ErrorHandler on_error;
  ICaptureSource::ClosedHandler on_closed;
  bool deliver_first_frame = true;
  std::optional<RecorderError> start_error;
  std::atomic<int> started{0};
  std::atomic<int> stopped{0};
};

class FakeCapture final : public ICaptureSource {
 public:
  explicit FakeCapture(FakeCaptureControl* control) : control_(control) {}

  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override {
    if (control_->start_error) throw RecorderErrorException(*control_->start_error);
    ++control_->started;
    control_->on_frame = std::move(on_frame);
    control_->on_error = std::move(on_error);
    control_->on_closed = std::move(on_closed);
    if (control_->deliver_first_frame) control_->on_frame({MakeNv12Frame(64, 48).get()});
  }
  void Stop() override { ++control_->stopped; }

 private:
  FakeCaptureControl* control_;
};

struct FakeEncoderControl {
  struct Frame {
    int64_t timestamp;
    int64_t duration;
  };
  std::mutex mutex;
  std::optional<VideoEncoderConfig> config;
  std::vector<Frame> frames;
  std::optional<RecorderError> open_error;
  std::optional<RecorderError> write_error;
  std::chrono::milliseconds write_time{0};
  int finalized = 0;
  int64_t audio_frames = 0;

  size_t Count() {
    std::lock_guard lock(mutex);
    return frames.size();
  }
};

class FakeEncoder final : public IMediaEncoder {
 public:
  explicit FakeEncoder(FakeEncoderControl* control) : control_(control) {}

  void Open(const VideoEncoderConfig& config) override {
    if (control_->open_error) throw RecorderErrorException(*control_->open_error);
    control_->config = config;
  }
  void WriteFrame(CVPixelBufferRef, int64_t timestamp, int64_t duration) override {
    std::this_thread::sleep_for(control_->write_time);
    std::lock_guard lock(control_->mutex);
    if (control_->write_error) throw RecorderErrorException(*control_->write_error);
    control_->frames.push_back({timestamp, duration});
  }
  void WriteAudio(const float*, uint32_t frames, int64_t) override {
    control_->audio_frames += frames;
  }
  void Finalize() override { ++control_->finalized; }
  EncoderInfo info() const override { return {false, "fake"}; }

 private:
  FakeEncoderControl* control_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_FAKE_CAPTURE_H_
