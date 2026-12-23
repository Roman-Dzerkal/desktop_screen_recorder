#ifndef DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

struct DecodedAudio {
  std::string codec;  // Caps name in the file, e.g. "audio/mpeg".
  uint32_t sample_rate = 0;
  uint32_t channels = 0;
  std::vector<float> samples;  // Interleaved.

  double seconds() const;
  // The sample of the first channel at |time| seconds.
  float At(double time) const;
  // When a tone of |frequency| Hz begins, in seconds, or -1.
  double FindTone(double frequency) const;
};

// Decodes the audio of an .mp4, .m4a or .wav file as most players do. Throws
// std::runtime_error if there is none.
DecodedAudio DecodeAudio(const std::string& path);

// Stereo frames of a tone.
std::vector<float> Tone(double frequency, double seconds, float volume = 0.5f);

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_
