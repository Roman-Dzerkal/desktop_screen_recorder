#include "audio_recorder.h"

#include "media_clock.h"

namespace desktop_screen_recorder {

namespace {

std::vector<std::unique_ptr<IAudioSource>> One(std::unique_ptr<IAudioSource> source) {
  std::vector<std::unique_ptr<IAudioSource>> sources;
  sources.push_back(std::move(source));
  return sources;
}

}  // namespace

AudioRecorder::AudioRecorder(std::vector<std::unique_ptr<IAudioSource>> sources)
    : sources_(std::move(sources)) {
  if (sources_.empty()) {
    throw RecorderErrorException(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  const AudioFormat first = sources_.front()->format();
  for (const auto& source : sources_) {
    const AudioFormat format = source->format();
    if (format.sample_rate != first.sample_rate || format.channels != first.channels) {
      throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                   "Audio sources have different formats.");
    }
  }
}

AudioRecorder::AudioRecorder(std::unique_ptr<IAudioSource> source) : AudioRecorder(One(std::move(source))) {}

AudioRecorder::~AudioRecorder() { StopSources(); }

void AudioRecorder::StopSources() {
  for (auto& source : sources_) source->Stop();
}

void AudioRecorder::Start(IAudioSink* sink, int64_t start_hns, ErrorHandler on_error) {
  sink_ = sink;
  const AudioFormat audio = format();
  {
    std::lock_guard lock(mutex_);
    mixer_.emplace(audio.channels, sources_.size(),
                   [this, audio](const float* samples, uint32_t frames, int64_t position) {
                     sink_->WriteAudio(samples, frames,
                                       position * kHnsPerSecond / audio.sample_rate);
                   });
    timelines_.clear();
    for (size_t i = 0; i < sources_.size(); ++i) {
      timelines_.emplace_back(audio, start_hns,
                              [this, i](const float* samples, uint32_t frames, int64_t position) {
                                mixer_->Add(i, samples, frames, position);
                              });
    }
  }

  auto fail = [this, on_error](const RecorderError& error) {
    {
      std::lock_guard lock(mutex_);
      if (failed_) return;
      failed_ = true;
    }
    if (on_error) on_error(error);
  };
  try {
    for (size_t i = 0; i < sources_.size(); ++i) {
      sources_[i]->Start(
          [this, i, fail](const AudioPacket& packet) {
            std::optional<RecorderError> failure;
            {
              std::lock_guard lock(mutex_);
              if (failed_) return;
              try {
                timelines_[i].Push(packet);
              } catch (const RecorderErrorException& e) {
                failure = e.error();  // Must not escape into the capture thread.
              }
            }
            if (failure) fail(*failure);
          },
          fail);
    }
  } catch (...) {
    StopSources();
    throw;
  }
}

void AudioRecorder::Pause(int64_t time_hns) {
  std::lock_guard lock(mutex_);
  for (AudioTimeline& timeline : timelines_) timeline.Pause(time_hns);
}

void AudioRecorder::Resume(int64_t time_hns) {
  std::lock_guard lock(mutex_);
  for (AudioTimeline& timeline : timelines_) timeline.Resume(time_hns);
}

void AudioRecorder::Finish(int64_t duration_hns) {
  StopSources();
  std::lock_guard lock(mutex_);
  if (failed_) return;
  for (AudioTimeline& timeline : timelines_) timeline.Finish(duration_hns);
}

}  // namespace desktop_screen_recorder
