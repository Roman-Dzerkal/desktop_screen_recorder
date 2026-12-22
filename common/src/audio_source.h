#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_SOURCE_H_

#include <cstdint>
#include <functional>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// 32-bit float PCM, interleaved.
struct AudioFormat {
  uint32_t sample_rate = 48000;
  uint32_t channels = 2;
};

// A block of captured audio, or a heartbeat when |frames| is 0.
struct AudioPacket {
  const float* samples;  // frames * channels values; unused when |silent|.
  uint32_t frames;
  // Monotonic time of the first frame (100 ns units, see media_clock.h). For a
  // heartbeat: the time it was sent, meaning nothing was captured before.
  int64_t time_hns;
  bool silent;  // The device reported silence: treat the samples as zeros.
};

// Source of audio (system output, microphone...).
class IAudioSource {
 public:
  using PacketHandler = std::function<void(const AudioPacket&)>;
  using ErrorHandler = std::function<void(const RecorderError&)>;

  virtual ~IAudioSource() = default;

  // Format of every packet.
  virtual AudioFormat format() const = 0;

  // Starts delivering packets on a background thread, with heartbeats while
  // nothing is captured. Handlers must return quickly. Throws
  // RecorderErrorException (kAudioUnavailable, kAudioDeviceNotFound).
  virtual void Start(PacketHandler on_packet, ErrorHandler on_error) = 0;

  // Stops capture. After it returns no handler is invoked anymore.
  // Idempotent. Must not be called from inside a handler.
  virtual void Stop() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_SOURCE_H_
