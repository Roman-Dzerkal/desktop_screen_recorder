#ifndef DESKTOP_SCREEN_RECORDER_WASAPI_LOOPBACK_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_WASAPI_LOOPBACK_SOURCE_H_

#include <atomic>
#include <thread>

#include "audio_source.h"

namespace desktop_screen_recorder {

// Captures what the default output device plays (WASAPI loopback, shared
// mode), converted by Windows to 48 kHz stereo float whatever the device's
// own format. Polls every 10 ms and sends a heartbeat when nothing was
// played. When the device goes away (headphones unplugged), it reopens the
// new default device and sends heartbeats in between. A change of the
// default device alone keeps capturing the old one.
class WasapiLoopbackSource final : public IAudioSource {
 public:
  WasapiLoopbackSource() = default;
  ~WasapiLoopbackSource() override;

  WasapiLoopbackSource(const WasapiLoopbackSource&) = delete;
  WasapiLoopbackSource& operator=(const WasapiLoopbackSource&) = delete;

  AudioFormat format() const override { return {48000, 2}; }

  // kAudioUnavailable when there is no output device or it cannot be
  // captured.
  void Start(PacketHandler on_packet, ErrorHandler on_error) override;
  void Stop() override;

 private:
  std::thread thread_;
  std::atomic<bool> stop_{false};
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WASAPI_LOOPBACK_SOURCE_H_
