#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_SINK_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_SINK_H_

#include <cstdint>

namespace desktop_screen_recorder {

// An encoded audio track (AAC in an MP4 or M4A file, or PCM in a WAV file).
// Its input is 32-bit float interleaved samples.
struct AudioStreamConfig {
  uint32_t sample_rate;  // 44100 or 48000.
  uint32_t channels;     // 1 or 2.
  uint32_t bitrate;      // AAC only: 96000, 128000, 160000 or 192000.
};

// Receives the audio track of a recording: a gapless sequence of 32-bit
// float interleaved samples in the format the sink was opened with.
class IAudioSink {
 public:
  virtual ~IAudioSink() = default;

  // |timestamp_hns| is the position of the first frame from the start of
  // the recording. May be called from a different thread than the video.
  // Throws RecorderErrorException.
  virtual void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_SINK_H_
