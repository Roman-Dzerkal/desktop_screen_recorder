#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_MIXER_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_MIXER_H_

#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

namespace desktop_screen_recorder {

// Mixes aligned tracks into one: each input is a gapless sequence of frames
// from position 0 (as AudioTimeline writes them), possibly delivered at a
// different pace. Frames are summed and clipped to [-1, 1], and written as
// soon as every input has them. With one input it passes frames through.
// Not thread-safe.
class AudioMixer {
 public:
  static constexpr uint32_t kMaxChunkFrames = 4800;

  using Writer = std::function<void(const float* samples, uint32_t frames, int64_t position)>;

  AudioMixer(uint32_t channels, size_t inputs, Writer write);

  // |position| must continue where this input's previous frames ended.
  void Add(size_t input, const float* samples, uint32_t frames, int64_t position);

  // Frames written so far.
  int64_t position() const { return position_; }

 private:
  void Flush();

  uint32_t channels_;
  Writer write_;
  std::vector<std::deque<float>> pending_;  // Per input, from position_.
  std::vector<float> mixed_;
  int64_t position_ = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_MIXER_H_
