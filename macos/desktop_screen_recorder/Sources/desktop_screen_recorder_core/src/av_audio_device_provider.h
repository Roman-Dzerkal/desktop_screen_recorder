#ifndef DESKTOP_SCREEN_RECORDER_AV_AUDIO_DEVICE_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_AV_AUDIO_DEVICE_PROVIDER_H_

#include "audio_device_provider.h"

namespace desktop_screen_recorder {

// The connected microphones (built-in, USB, virtual) from AVFoundation; the
// id is AVCaptureDevice.uniqueID. Needs no permission. Private aggregate
// devices of this process are left out.
class AvAudioDeviceProvider final : public IAudioDeviceProvider {
 public:
  std::vector<AudioDeviceInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AV_AUDIO_DEVICE_PROVIDER_H_
