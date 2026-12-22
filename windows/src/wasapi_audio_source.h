#ifndef DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_SOURCE_H_

#include <atomic>
#include <memory>
#include <string>
#include <thread>

#include "audio_source.h"

namespace desktop_screen_recorder {

// Captures an audio endpoint with WASAPI in shared mode, converted by
// Windows to 48 kHz stereo float whatever the device's own format:
// - SystemOutput(): what the default output device plays (loopback);
// - Microphone(id): a capture device, or the default one for an empty id.
// Polls every 10 ms and sends a heartbeat when nothing was captured. When
// the device goes away (unplugged), it keeps trying to open the endpoint
// again (the new default device, or the same id when it comes back) and
// sends heartbeats in between, so the track continues with silence.
class WasapiAudioSource final : public IAudioSource {
 public:
  static std::unique_ptr<WasapiAudioSource> SystemOutput();
  static std::unique_ptr<WasapiAudioSource> Microphone(std::wstring device_id);

  ~WasapiAudioSource() override;

  WasapiAudioSource(const WasapiAudioSource&) = delete;
  WasapiAudioSource& operator=(const WasapiAudioSource&) = delete;

  AudioFormat format() const override { return {48000, 2}; }

  // System output: kAudioUnavailable when there is no output device or it
  // cannot be captured. Microphone: kAudioDeviceNotFound when the device
  // (or any microphone, for the default) does not exist, kAudioUnavailable
  // when it cannot be opened.
  void Start(PacketHandler on_packet, ErrorHandler on_error) override;
  void Stop() override;

 private:
  WasapiAudioSource(bool loopback, std::wstring device_id)
      : loopback_(loopback), device_id_(std::move(device_id)) {}

  bool loopback_;
  std::wstring device_id_;  // Empty: the default device.
  std::thread thread_;
  std::atomic<bool> stop_{false};
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_SOURCE_H_
