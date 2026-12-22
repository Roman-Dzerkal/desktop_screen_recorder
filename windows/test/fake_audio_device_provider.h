#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_DEVICE_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_DEVICE_PROVIDER_H_

#include <vector>

#include "src/audio_device_provider.h"

namespace desktop_screen_recorder {
namespace test {

// Returns |devices| as set by the test.
class FakeAudioDeviceProvider final : public IAudioDeviceProvider {
 public:
  std::vector<AudioDeviceInfo> List() const override { return devices; }

  std::vector<AudioDeviceInfo> devices = {
      {L"{0.0.1.00000000}.{mic-1}", L"Microphone (USB Audio)", true},
      {L"{0.0.1.00000000}.{mic-2}", L"Headset \x00e9", false},
  };
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_AUDIO_DEVICE_PROVIDER_H_
