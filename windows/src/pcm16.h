#ifndef DESKTOP_SCREEN_RECORDER_PCM16_H_
#define DESKTOP_SCREEN_RECORDER_PCM16_H_

#include <algorithm>
#include <cstdint>

namespace desktop_screen_recorder {

// Converts float samples (clamped to [-1, 1]) to 16-bit PCM.
inline void ConvertToPcm16(const float* samples, uint32_t values, int16_t* pcm) {
  for (uint32_t i = 0; i < values; ++i) {
    const float value = std::clamp(samples[i], -1.0f, 1.0f);
    pcm[i] = static_cast<int16_t>(value * 32767.0f);
  }
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PCM16_H_
