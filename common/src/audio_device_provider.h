#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_DEVICE_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_DEVICE_PROVIDER_H_

#include <vector>

#include "platform_types.h"

namespace desktop_screen_recorder {

// An audio capture device (microphone). Mirrors AudioDevice in
// lib/src/models/audio_device.dart.
struct AudioDeviceInfo {
  PlatformString id;    // Endpoint id, passed back as MicrophoneSource.deviceId.
  PlatformString name;  // Friendly name, e.g. "Microphone (USB Audio)".
  bool is_default;
};

// Lists the active audio capture devices.
class IAudioDeviceProvider {
 public:
  virtual ~IAudioDeviceProvider() = default;

  // The default device first. Empty when there is none.
  virtual std::vector<AudioDeviceInfo> List() const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_DEVICE_PROVIDER_H_
