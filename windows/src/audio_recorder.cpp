#include "audio_recorder.h"

#include "media_clock.h"

namespace desktop_screen_recorder {

AudioRecorder::AudioRecorder(std::unique_ptr<IAudioSource> source) : source_(std::move(source)) {}

AudioRecorder::~AudioRecorder() { source_->Stop(); }

void AudioRecorder::Write(const float* samples, uint32_t frames, int64_t position) {
  const AudioFormat audio = source_->format();
  sink_->WriteAudio(samples, frames, position * kHnsPerSecond / audio.sample_rate);
}

void AudioRecorder::Start(IAudioSink* sink, int64_t start_hns, ErrorHandler on_error) {
  sink_ = sink;
  timeline_.emplace(source_->format(), start_hns,
                    [this](const float* samples, uint32_t frames, int64_t position) {
                      Write(samples, frames, position);
                    });
  auto fail = [this, on_error](const RecorderError& error) {
    {
      std::lock_guard lock(mutex_);
      if (failed_) return;
      failed_ = true;
    }
    if (on_error) on_error(error);
  };
  source_->Start(
      [this, fail](const AudioPacket& packet) {
        {
          std::lock_guard lock(mutex_);
          if (failed_) return;
        }
        try {
          timeline_->Push(packet);
        } catch (const RecorderErrorException& e) {
          fail(e.error());  // Must not escape into the capture thread.
        }
      },
      fail);
}

void AudioRecorder::Finish(int64_t duration_hns) {
  source_->Stop();
  std::lock_guard lock(mutex_);
  if (timeline_ && !failed_) timeline_->Finish(duration_hns);
}

}  // namespace desktop_screen_recorder
