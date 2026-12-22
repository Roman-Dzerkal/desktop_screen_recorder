#include "audio_mixer.h"

#include <algorithm>

namespace desktop_screen_recorder {

AudioMixer::AudioMixer(uint32_t channels, size_t inputs, Writer write)
    : channels_(channels), write_(std::move(write)), pending_(inputs) {}

void AudioMixer::Add(size_t input, const float* samples, uint32_t frames, int64_t position) {
  (void)position;  // Contiguous by contract; kept for symmetry with Writer.
  if (pending_.size() == 1) {
    write_(samples, frames, position_);
    position_ += frames;
    return;
  }
  pending_[input].insert(pending_[input].end(), samples, samples + size_t{frames} * channels_);
  Flush();
}

void AudioMixer::Flush() {
  size_t ready = pending_[0].size();
  for (const auto& input : pending_) ready = std::min(ready, input.size());
  int64_t frames = static_cast<int64_t>(ready / channels_);
  while (frames > 0) {
    const auto chunk = static_cast<uint32_t>(std::min<int64_t>(frames, kMaxChunkFrames));
    const size_t values = size_t{chunk} * channels_;
    mixed_.assign(values, 0.0f);
    for (auto& input : pending_) {
      for (size_t i = 0; i < values; ++i) mixed_[i] += input[i];
      input.erase(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(values));
    }
    for (float& value : mixed_) value = std::clamp(value, -1.0f, 1.0f);
    write_(mixed_.data(), chunk, position_);
    position_ += chunk;
    frames -= chunk;
  }
}

}  // namespace desktop_screen_recorder
