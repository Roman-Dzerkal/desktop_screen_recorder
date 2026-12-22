#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_PROVIDERS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_PROVIDERS_H_

#include <optional>
#include <vector>

#include "src/audio_device_provider.h"
#include "src/monitor_provider.h"
#include "src/recorder_error.h"
#include "src/window_provider.h"

namespace desktop_screen_recorder {
namespace test {

// Returns |items| as set by the test, or throws |error| if set.
template <typename Interface, typename Item>
class FakeProvider : public Interface {
 public:
  explicit FakeProvider(std::vector<Item> initial) : items(std::move(initial)) {}

  std::vector<Item> List() const override {
    if (error) throw RecorderErrorException(*error);
    return items;
  }

  std::vector<Item> items;
  std::optional<RecorderError> error;
};

// By default: a 4K primary monitor and a 1080p monitor to its left.
struct FakeMonitorProvider final : FakeProvider<IMonitorProvider, MonitorInfo> {
  FakeMonitorProvider()
      : FakeProvider({{"DP-1", "Primary Display", 0, 0, 3840, 2160, true},
                      {"HDMI-1", "", -1920, 120, 1920, 1080, false}}) {}
};

struct FakeWindowProvider final : FakeProvider<IWindowProvider, WindowInfo> {
  FakeWindowProvider()
      : FakeProvider({{0x2000007, "Заметки", "gedit", -8, 100, 1200, 800, false},
                      {0x3000001, "Terminal", "", 0, 0, 160, 28, true}}) {}
};

struct FakeAudioDeviceProvider final : FakeProvider<IAudioDeviceProvider, AudioDeviceInfo> {
  FakeAudioDeviceProvider()
      : FakeProvider({{"alsa_input.usb-mic", "Microphone (USB Audio)", true},
                      {"alsa_input.headset", "Headset é", false}}) {}
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_PROVIDERS_H_
