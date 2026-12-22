#include "recording_session.h"

#include <algorithm>
#include <utility>

#include "media_clock.h"

namespace desktop_screen_recorder {

namespace {
constexpr auto kFirstFrameTimeout = std::chrono::seconds(3);

}  // namespace

RecordingSession::RecordingSession(std::unique_ptr<ICaptureSource> capture,
                                   std::unique_ptr<IVideoEncoder> encoder,
                                   winrt::com_ptr<ID3D11Device> device,
                                   std::unique_ptr<IFrameProcessor> processor,
                                   std::unique_ptr<AudioRecorder> audio,
                                   IAudioSink* audio_sink,
                                   std::unique_ptr<IAudioFileWriter> audio_file)
    : capture_(std::move(capture)),
      encoder_(std::move(encoder)),
      audio_file_(std::move(audio_file)),
      audio_sink_(audio_sink),
      audio_(std::move(audio)),
      processor_(std::move(processor)),
      device_(std::move(device)) {
  if (!processor_) {
    processor_ = std::make_unique<PassthroughProcessor>(
        VideoSize{capture_->width(), capture_->height()});
  }
}

RecordingSession::~RecordingSession() { Halt(); }

void RecordingSession::Start(const RecordingOptions& options, ErrorHandler on_error,
                             ClosedHandler on_source_closed) {
  fps_ = options.fps;
  on_error_ = std::move(on_error);
  on_source_closed_ = std::move(on_source_closed);
  slot_ = std::make_unique<LatestFrameSlot>(device_, capture_->width(),
                                            capture_->height());
  const VideoSize output = processor_->output_size();
  std::optional<AudioStreamConfig> audio_config;
  if (audio_) {
    const AudioFormat format = audio_->format();
    audio_config = AudioStreamConfig{format.sample_rate, format.channels,
                                     AudioBitrateFor(options.quality)};
  }
  video_size_ = encoder_->Open(
      {options.output_path, output.width, output.height, fps_,
       BitrateFor(options.quality, output.width, output.height, fps_), audio_config,
       processor_->output_format()});
  if (audio_ && audio_file_) {
    audio_file_->Open(*audio_config);
    fanout_.emplace(std::vector<IAudioSink*>{audio_sink_, audio_file_.get()});
  }

  capture_->Start(
      [this](const CapturedFrame& frame) {
        try {
          slot_->Put(frame);
        } catch (const RecorderErrorException& e) {
          Fail(e.error());  // Must not escape into the capture callback.
        }
      },
      [this](const RecorderError& error) { Fail(error); }, [this] { OnSourceClosed(); });

  if (!slot_->WaitForFirstFrame(kFirstFrameTimeout)) {
    capture_->Stop();
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "No frames were captured from the screen.");
  }
  // Video frame 0 and audio position 0 are both at this moment.
  const int64_t start_hns = QpcNowHns();
  const auto start = std::chrono::steady_clock::now();
  if (audio_) {
    try {
      audio_->Start(fanout_ ? static_cast<IAudioSink*>(&*fanout_) : audio_sink_, start_hns, [this](const RecorderError& error) { Fail(error); });
    } catch (...) {
      capture_->Stop();
      throw;
    }
  }
  start_ = start;  // The worker is not running yet.
  worker_ = std::thread(&RecordingSession::Run, this);
}

RecordingSummary RecordingSession::Stop() {
  Halt();

  std::optional<RecorderError> error;
  int64_t frames = 0;
  {
    std::lock_guard lock(mutex_);
    error = error_;
    frames = frames_in_timeline_;
  }
  if (!error && audio_) {
    try {
      audio_->Finish(TimestampHns(frames));
    } catch (const RecorderErrorException& e) {
      error = e.error();
    }
  }
  audio_.reset();  // Nothing writes to the encoder or the audio file after this.
  if (!error && audio_file_) {
    try {
      audio_file_->Finalize();
    } catch (const RecorderErrorException& e) {
      error = e.error();
    }
    audio_file_.reset();
  }
  if (error) {
    try {
      if (audio_file_) audio_file_->Finalize();  // Best effort: release the files.
    } catch (const RecorderErrorException&) {
    }
    try {
      encoder_->Finalize();
    } catch (const RecorderErrorException&) {
    }
    throw RecorderErrorException(*error);
  }
  encoder_->Finalize();
  return {video_size_.width, video_size_.height, TimestampHns(frames), encoder_->info()};
}

void RecordingSession::Pause() {
  const int64_t now = QpcNowHns();
  {
    std::lock_guard lock(mutex_);
    if (paused_ || stop_requested_) return;
    paused_ = true;
    paused_at_hns_ = now;
  }
  if (audio_) audio_->Pause(now);
  wake_.notify_all();
}

void RecordingSession::Resume() {
  const int64_t now = QpcNowHns();
  {
    std::lock_guard lock(mutex_);
    if (!paused_) return;
    paused_ = false;
    // The video continues from where it was paused.
    start_ += std::chrono::nanoseconds((now - paused_at_hns_) * 100);
  }
  if (audio_) audio_->Resume(now);
  wake_.notify_all();
}

void RecordingSession::Halt() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
  if (capture_) capture_->Stop();
}

void RecordingSession::OnSourceClosed() {
  {
    std::lock_guard lock(mutex_);
    if (error_ || source_closed_) return;
    source_closed_ = true;
    stop_requested_ = true;  // Keep what was recorded; write no more frames.
  }
  wake_.notify_all();
  if (on_source_closed_) on_source_closed_();
}

void RecordingSession::Fail(const RecorderError& error) {
  {
    std::lock_guard lock(mutex_);
    if (error_) return;  // Report only the first failure.
    error_ = error;
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (on_error_) on_error_(error);
}

int64_t RecordingSession::TimestampHns(int64_t frame_index) const {
  // Exact integer math avoids drift for rates like 24 or 60 fps.
  return frame_index * kHnsPerSecond / fps_;
}

void RecordingSession::Run() {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);

  using Clock = std::chrono::steady_clock;
  // Called with the lock held.
  const auto frame_time = [this](int64_t index) {
    return start_ + std::chrono::nanoseconds(TimestampHns(index) * 100);
  };

  int64_t index = 0;
  std::unique_lock lock(mutex_);
  while (true) {
    // Frame 0 is always written, so even an immediate Stop() yields a valid
    // file (an MP4 without samples cannot be finalized).
    if (index > 0) {
      wake_.wait_until(lock, frame_time(index), [this] { return stop_requested_ || paused_; });
      if (stop_requested_) break;
      if (paused_) {
        // Resume() moves start_, so the next frame is due right away.
        wake_.wait(lock, [this] { return stop_requested_ || !paused_; });
        if (stop_requested_) break;
        continue;
      }
      if (Clock::now() < frame_time(index)) continue;  // Spurious wake-up.
    }
    if (index == 0 && error_) break;  // Capture failed before the first frame.
    const Clock::time_point start = start_;
    lock.unlock();

    // If the encoder fell behind, skip to the current slot instead of
    // writing a burst of late frames.
    const int64_t elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                   Clock::now() - start)
                                   .count();
    index = std::max(index, elapsed_ns / 100 * fps_ / kHnsPerSecond);

    std::optional<RecorderError> failure;
    try {
      // Never null here: Start() waits for the first frame.
      const FrameSnapshot snapshot = slot_->Snapshot();
      if (snapshot.texture) {
        encoder_->WriteFrame(processor_->Process(snapshot.texture, snapshot.content), TimestampHns(index),
                             TimestampHns(index + 1) - TimestampHns(index));
      }
    } catch (const RecorderErrorException& e) {
      failure = e.error();
    }
    if (failure) {
      Fail(*failure);
      lock.lock();
      break;
    }

    lock.lock();
    frames_in_timeline_ = ++index;
  }
  lock.unlock();

  winrt::uninit_apartment();
}

}  // namespace desktop_screen_recorder
