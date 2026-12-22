#ifndef DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_DEVICE_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_DEVICE_PROVIDER_H_

#include "audio_device_provider.h"

namespace desktop_screen_recorder {

// Lists active capture endpoints with the MMDevice API. Needs COM on the
// calling thread (either apartment).
class WasapiAudioDeviceProvider final : public IAudioDeviceProvider {
 public:
  std::vector<AudioDeviceInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WASAPI_AUDIO_DEVICE_PROVIDER_H_
