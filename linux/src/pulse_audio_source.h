#ifndef DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCE_H_

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "audio_source.h"

namespace desktop_screen_recorder {

// What to record while a device is unplugged.
enum class WhenUnplugged {
  kFollowServer,  // The device that the server chooses instead.
  kSilence,       // Nothing, until the device is back.
};

// Records a source of the PulseAudio server, which on current systems is
// PipeWire. The server converts to 48 kHz stereo.
//
// When the server goes away, silence follows until it is back.
class PulseAudioSource final : public IAudioSource {
 public:
  // The source that carries what the default output device plays.
  static constexpr char kSystemOutput[] = "@DEFAULT_MONITOR@";

  // |device| is the name of a PulseAudio source.
  explicit PulseAudioSource(std::string device,
                            WhenUnplugged when_unplugged = WhenUnplugged::kFollowServer);
  ~PulseAudioSource() override;

  AudioFormat format() const override { return {}; }
  void Start(PacketHandler on_packet, ErrorHandler on_error) override;
  void Stop() override;

 private:
  class Stream;

  std::unique_ptr<Stream> OpenStream() const;
  void Run(std::unique_ptr<Stream> stream, const PacketHandler& on_packet);
  // Returns false once Stop() was called.
  bool Sleep(std::chrono::milliseconds time);

  const std::string device_;
  const WhenUnplugged when_unplugged_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_requested_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCE_H_
