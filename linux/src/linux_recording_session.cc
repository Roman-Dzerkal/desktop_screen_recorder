#include "linux_recording_session.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "error_from_exception.h"
#include "media_clock.h"
#include "media_time.h"

namespace desktop_screen_recorder {

namespace {

constexpr auto kFirstFrameTimeout = std::chrono::seconds(3);

std::chrono::steady_clock::time_point ToTimePoint(int64_t hns) {
  return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(hns * 100));
}

}  // namespace

LinuxRecordingSession::LinuxRecordingSession(std::unique_ptr<ICaptureSource> capture,
                                             std::unique_ptr<IFrameProcessor> processor,
                                             std::unique_ptr<IVideoEncoder> encoder)
    : encoder_(std::move(encoder)),
      processor_(std::move(processor)),
      capture_(std::move(capture)) {}

LinuxRecordingSession::~LinuxRecordingSession() { Halt(); }

void LinuxRecordingSession::Start(const RecordingOptions& options, ErrorHandler on_error,
                                  ClosedHandler on_source_closed) {
  fps_ = options.fps;
  on_error_ = std::move(on_error);
  on_source_closed_ = std::move(on_source_closed);
  const VideoSize size = processor_->output_size();
  encoder_->Open({options.output_path, size, fps_,
                  BitrateFor(options.quality, size.width, size.height, fps_)});

  capture_->Start([this](const CapturedFrame& frame) { slot_.Put(frame); },
                  [this](const RecorderError& error) { Fail(error); },
                  [this] { OnSourceClosed(); });
  if (!slot_.WaitForFirstFrame(kFirstFrameTimeout)) {
    capture_->Stop();
    std::lock_guard lock(mutex_);
    throw RecorderErrorException(error_.value_or(RecorderError{
        ErrorCode::kCaptureUnavailable, "No frames were captured from the screen.",
        std::nullopt}));
  }
  {
    std::lock_guard lock(mutex_);
    start_hns_ = MonotonicNowHns();
  }
  worker_ = std::thread(&LinuxRecordingSession::Run, this);
}

RecordingSummary LinuxRecordingSession::Stop() {
  Halt();
  std::optional<RecorderError> error;
  int64_t frames = 0;
  {
    std::lock_guard lock(mutex_);
    error = error_;
    frames = frames_in_timeline_;
  }
  if (error) {
    try {
      encoder_->Finalize();  // Best effort: keep what was recorded.
    } catch (const RecorderErrorException&) {
    }
    throw RecorderErrorException(*error);
  }
  encoder_->Finalize();
  const VideoSize size = processor_->output_size();
  return {size.width, size.height, TimestampHns(frames), encoder_->info()};
}

void LinuxRecordingSession::Pause() {
  {
    std::lock_guard lock(mutex_);
    if (paused_ || stop_requested_) return;
    paused_ = true;
    paused_at_hns_ = MonotonicNowHns();
  }
  wake_.notify_all();
}

void LinuxRecordingSession::Resume() {
  {
    std::lock_guard lock(mutex_);
    if (!paused_) return;
    paused_ = false;
    // The video continues from where it was paused.
    start_hns_ += MonotonicNowHns() - paused_at_hns_;
  }
  wake_.notify_all();
}

void LinuxRecordingSession::Halt() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
  if (capture_) capture_->Stop();
}

void LinuxRecordingSession::OnSourceClosed() {
  {
    std::lock_guard lock(mutex_);
    if (error_ || source_closed_) return;
    source_closed_ = true;
    stop_requested_ = true;  // Keep what was recorded; write no more frames.
  }
  wake_.notify_all();
  if (on_source_closed_) on_source_closed_();
}

void LinuxRecordingSession::Fail(const RecorderError& error) {
  {
    std::lock_guard lock(mutex_);
    if (error_) return;  // Report only the first failure.
    error_ = error;
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (on_error_) on_error_(error);
}

int64_t LinuxRecordingSession::TimestampHns(int64_t frame_index) const {
  // Exact integer math avoids drift for rates like 24 or 60 fps.
  return frame_index * kHnsPerSecond / fps_;
}

void LinuxRecordingSession::Run() {
  int64_t index = 0;
  std::unique_lock lock(mutex_);
  while (true) {
    // Frame 0 is always written, so even an immediate Stop() yields a valid
    // file (an MP4 without samples cannot be finalized).
    if (index > 0) {
      const int64_t due_hns = start_hns_ + TimestampHns(index);
      wake_.wait_until(lock, ToTimePoint(due_hns), [this] { return stop_requested_ || paused_; });
      if (stop_requested_) break;
      if (paused_) {
        // Resume() moves the start, so the next frame is due right away.
        wake_.wait(lock, [this] { return stop_requested_ || !paused_; });
        if (stop_requested_) break;
        continue;
      }
    }
    if (index == 0 && error_) break;  // Capture failed before the first frame.
    const int64_t start_hns = start_hns_;
    lock.unlock();

    // If the encoder fell behind, skip to the current slot instead of
    // writing a burst of late frames.
    index = std::max(index, (MonotonicNowHns() - start_hns) * fps_ / kHnsPerSecond);
    std::optional<RecorderError> failure;
    try {
      // Never empty here: Start() waits for the first frame.
      if (const auto frame = slot_.Snapshot()) {
        encoder_->WriteFrame(processor_->Process(*frame), TimestampHns(index),
                             TimestampHns(index + 1) - TimestampHns(index));
      }
    } catch (...) {
      failure = ErrorFromCurrentException(ErrorCode::kRecordingFailed);
    }
    if (failure) {
      Fail(*failure);
      return;
    }

    lock.lock();
    frames_in_timeline_ = ++index;
  }
}

}  // namespace desktop_screen_recorder
