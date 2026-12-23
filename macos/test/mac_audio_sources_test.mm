#include "src/mac_audio_sources.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "test/fake_audio_source.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

class FakeDevices final : public IAudioDeviceProvider {
 public:
  explicit FakeDevices(std::vector<AudioDeviceInfo> devices) : devices_(std::move(devices)) {}
  std::vector<AudioDeviceInfo> List() const override { return devices_; }

 private:
  std::vector<AudioDeviceInfo> devices_;
};

// Records what was built and whether the permission was asked for.
struct Built {
  int system_audio = 0;
  std::vector<std::string> microphones;
  int access_checks = 0;
  bool deny_access = false;

  AudioSourceMakers Makers() {
    return {
        [this] {
          ++system_audio;
          return std::make_unique<FakeAudioSource>();
        },
        [this](const std::string& id) {
          microphones.push_back(id);
          return std::make_unique<FakeAudioSource>();
        },
        [this] {
          ++access_checks;
          if (deny_access) {
            throw RecorderErrorException(ErrorCode::kAudioUnavailable, "no permission");
          }
        },
    };
  }
};

const FakeDevices kTwoMicrophones({{"usb", "USB", true}, {"built-in", "Built-in", false}});

ErrorCode ErrorOf(const std::function<void()>& call) {
  try {
    call();
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
  return ErrorCode::kRecordingFailed;
}

}  // namespace

TEST(MacAudioSourcesTest, BuildsWhatIsAskedFor) {
  Built built;
  AudioCaptureOptions options;
  options.system_audio = true;
  options.microphone = MicrophoneOptions{"built-in"};
  EXPECT_EQ(CreateMacAudioSources(options, kTwoMicrophones, built.Makers()).size(), 2u);
  EXPECT_EQ(built.system_audio, 1);
  EXPECT_EQ(built.microphones, std::vector<std::string>{"built-in"});
  EXPECT_EQ(built.access_checks, 1);
}

// The system audio needs the Screen Recording permission, which the stream
// checks; the Microphone permission is asked for only with a microphone.
TEST(MacAudioSourcesTest, SystemAudioAloneDoesNotAskForTheMicrophone) {
  Built built;
  AudioCaptureOptions options;
  options.system_audio = true;
  EXPECT_EQ(CreateMacAudioSources(options, kTwoMicrophones, built.Makers()).size(), 1u);
  EXPECT_EQ(built.access_checks, 0);
}

TEST(MacAudioSourcesTest, AnEmptyIdIsTheDefaultMicrophone) {
  Built built;
  AudioCaptureOptions options;
  options.microphone = MicrophoneOptions{};
  CreateMacAudioSources(options, kTwoMicrophones, built.Makers());
  EXPECT_EQ(built.microphones, std::vector<std::string>{""});
}

TEST(MacAudioSourcesTest, FailsBeforeBuildingAnything) {
  Built built;
  AudioCaptureOptions options;
  options.system_audio = true;
  options.microphone = MicrophoneOptions{"gone"};
  EXPECT_EQ(ErrorOf([&] { CreateMacAudioSources(options, kTwoMicrophones, built.Makers()); }),
            ErrorCode::kAudioDeviceNotFound);
  options.microphone = MicrophoneOptions{};
  EXPECT_EQ(ErrorOf([&] { CreateMacAudioSources(options, FakeDevices({}), built.Makers()); }),
            ErrorCode::kAudioDeviceNotFound);
  built.deny_access = true;
  EXPECT_EQ(ErrorOf([&] { CreateMacAudioSources(options, kTwoMicrophones, built.Makers()); }),
            ErrorCode::kAudioUnavailable);
  EXPECT_EQ(ErrorOf([&] {
              CreateMacAudioSources(AudioCaptureOptions{}, kTwoMicrophones, built.Makers());
            }),
            ErrorCode::kAudioUnavailable);
  EXPECT_EQ(built.system_audio, 0);
  EXPECT_TRUE(built.microphones.empty());
}

}  // namespace test
}  // namespace desktop_screen_recorder
