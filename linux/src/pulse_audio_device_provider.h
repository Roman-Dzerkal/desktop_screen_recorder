#ifndef DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_DEVICE_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_DEVICE_PROVIDER_H_

#include "audio_device_provider.h"

namespace desktop_screen_recorder {

// Lists the microphones of the PulseAudio server; the id is the name of the
// source. What output devices play ("monitors") is left out.
class PulseAudioDeviceProvider final : public IAudioDeviceProvider {
 public:
  std::vector<AudioDeviceInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_DEVICE_PROVIDER_H_
