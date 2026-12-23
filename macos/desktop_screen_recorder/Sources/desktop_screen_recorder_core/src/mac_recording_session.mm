#include "mac_recording_session.h"

#import <Foundation/Foundation.h>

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

MacRecordingSession::MacRecordingSession(std::unique_ptr<ICaptureSource> capture,
                                         std::unique_ptr<IMediaEncoder> encoder, VideoSize size,
                                         SessionAudio audio)
    : encoder_(std::move(encoder)),
      audio_file_(std::move(audio.file)),
      audio_(std::move(audio.recorder)),
      capture_(std::move(capture)),
      size_(size) {}

MacRecordingSession::~MacRecordingSession() {
  // The controller destroys a session on its thread outside any pool: the
  // members go here, inside one.
  @autoreleasepool {
    Halt();
    audio_.reset();
    audio_sink_.reset();
    audio_file_.reset();
    encoder_.reset();
    capture_.reset();
  }
}

std::optional<AudioStreamConfig> MacRecordingSession::AudioConfig(VideoQuality quality) const {
  if (!audio_) return std::nullopt;
  const AudioFormat format = audio_->format();
  return AudioStreamConfig{format.sample_rate, format.channels, AudioBitrateFor(quality)};
}

void MacRecordingSession::Start(const RecordingOptions& options, ErrorHandler on_error,
                                ClosedHandler on_source_closed) {
  @autoreleasepool {
    fps_ = options.fps;
    on_error_ = std::move(on_error);
    on_source_closed_ = std::move(on_source_closed);
    const std::optional<AudioStreamConfig> audio = AudioConfig(options.quality);
    encoder_->Open({options.output_path, size_, fps_,
                    BitrateFor(options.quality, size_.width, size_.height, fps_),
                    options.hardware_encoder, audio});
    if (audio) {
      std::vector<IAudioSink*> sinks{encoder_.get()};
      if (audio_file_) {
        audio_file_->Open(*audio);
        sinks.push_back(audio_file_.get());
      }
      audio_sink_.emplace(std::move(sinks));
    }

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
    // Video frame 0 and audio position 0 are both at this moment.
    const int64_t start_hns = MonotonicNowHns();
    {
      std::lock_guard lock(mutex_);
      start_hns_ = start_hns;
    }
    worker_ = std::thread(&MacRecordingSession::Run, this);
    if (!audio_) return;
    // Opening the devices takes a while: the video does not wait for it.
    try {
      audio_->Start(&*audio_sink_, start_hns, [this](const RecorderError& error) { Fail(error); });
    } catch (...) {
      Halt();
      throw;
    }
  }
}

RecordingSummary MacRecordingSession::Stop() {
  @autoreleasepool {
    Halt();
    std::optional<RecorderError> error;
    int64_t frames = 0;
    {
      std::lock_guard lock(mutex_);
      error = error_;
      frames = frames_in_timeline_;
    }
    if (!error) {
      try {
        FinishAudio(TimestampHns(frames));
      } catch (const RecorderErrorException& e) {
        error = e.error();
      }
    }
    audio_.reset();  // Nothing writes to the encoder or the audio file any more.
    if (error) {
      // Best effort: keep what was recorded.
      try {
        if (audio_file_) audio_file_->Finalize();
      } catch (const RecorderErrorException&) {
      }
      try {
        encoder_->Finalize();
      } catch (const RecorderErrorException&) {
      }
      throw RecorderErrorException(*error);
    }
    encoder_->Finalize();
    return {size_.width, size_.height, TimestampHns(frames), encoder_->info()};
  }
}

void MacRecordingSession::FinishAudio(int64_t duration_hns) {
  if (!audio_) return;
  audio_->Finish(duration_hns);
  // Not a second time, should it fail.
  if (const auto file = std::move(audio_file_)) file->Finalize();
}

void MacRecordingSession::Pause() {
  const int64_t now = MonotonicNowHns();
  {
    std::lock_guard lock(mutex_);
    if (paused_ || stop_requested_) return;
    paused_ = true;
    paused_at_hns_ = now;
  }
  if (audio_) audio_->Pause(now);
  wake_.notify_all();
}

void MacRecordingSession::Resume() {
  const int64_t now = MonotonicNowHns();
  {
    std::lock_guard lock(mutex_);
    if (!paused_) return;
    paused_ = false;
    // The video continues from where it was paused.
    start_hns_ += now - paused_at_hns_;
  }
  if (audio_) audio_->Resume(now);
  wake_.notify_all();
}

void MacRecordingSession::Halt() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
  if (capture_) capture_->Stop();
}

void MacRecordingSession::OnSourceClosed() {
  {
    std::lock_guard lock(mutex_);
    if (error_ || source_closed_) return;
    source_closed_ = true;
    stop_requested_ = true;  // Keep what was recorded; write no more frames.
  }
  wake_.notify_all();
  if (on_source_closed_) on_source_closed_();
}

void MacRecordingSession::Fail(const RecorderError& error) {
  {
    std::lock_guard lock(mutex_);
    if (error_) return;  // Report only the first failure.
    error_ = error;
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (on_error_) on_error_(error);
}

int64_t MacRecordingSession::TimestampHns(int64_t frame_index) const {
  // Exact integer math avoids drift for rates like 24 or 60 fps.
  return frame_index * kHnsPerSecond / fps_;
}

void MacRecordingSession::Run() {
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
    @autoreleasepool {
      try {
        // Never empty here: Start() waits for the first frame.
        if (const auto frame = slot_.Snapshot()) {
          encoder_->WriteFrame(frame->pixels.get(), TimestampHns(index),
                               TimestampHns(index + 1) - TimestampHns(index));
        }
      } catch (...) {
        failure = ErrorFromCurrentException(ErrorCode::kRecordingFailed);
      }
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
