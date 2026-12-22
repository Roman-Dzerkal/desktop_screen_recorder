#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_SINK_FANOUT_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_SINK_FANOUT_H_

#include <utility>
#include <vector>

#include "audio_sink.h"

namespace desktop_screen_recorder {

// Writes the same audio track to several sinks, in order (e.g. the video
// file's AAC track and a separate audio file). The first failure is thrown.
class AudioSinkFanout final : public IAudioSink {
 public:
  // The sinks must outlive the fan-out.
  explicit AudioSinkFanout(std::vector<IAudioSink*> sinks) : sinks_(std::move(sinks)) {}

  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override {
    for (IAudioSink* sink : sinks_) sink->WriteAudio(samples, frames, timestamp_hns);
  }

 private:
  std::vector<IAudioSink*> sinks_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_SINK_FANOUT_H_
