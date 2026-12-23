#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_CAPTURE_H_

#include <chrono>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "src/capture_source.h"
#include "src/frame_processor.h"
#include "src/media_encoder.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

// Outlives the session it is used in.
struct FakeCaptureControl {
  ICaptureSource::FrameHandler on_frame;
  ICaptureSource::ErrorHandler on_error;
  ICaptureSource::ClosedHandler on_closed;
  bool deliver_first_frame = true;
  bool stopped = false;
};

class FakeCapture final : public ICaptureSource {
 public:
  explicit FakeCapture(FakeCaptureControl* control) : control_(control) {}

  VideoSize size() const override { return {64, 48}; }
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override {
    control_->on_frame = std::move(on_frame);
    control_->on_error = std::move(on_error);
    control_->on_closed = std::move(on_closed);
    if (control_->deliver_first_frame) {
      control_->on_frame(TestFrame(64, 48, {255, 255, 255}).frame());
    }
  }
  void Stop() override { control_->stopped = true; }

 private:
  FakeCaptureControl* control_;
};

// Passes frames on.
class FakeProcessor final : public IFrameProcessor {
 public:
  VideoSize output_size() const override { return {64, 48}; }
  GstBuffer* Process(const FrameSnapshot& frame) override {
    last_.reset(gst_buffer_ref(frame.buffer.get()));
    return last_.get();
  }

 private:
  GstBufferPtr last_;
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
  void WriteFrame(GstBuffer*, int64_t timestamp, int64_t duration) override {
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

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_CAPTURE_H_
