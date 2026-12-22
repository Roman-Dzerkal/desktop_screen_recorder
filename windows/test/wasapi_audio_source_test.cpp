// Captures the real default output and input devices. Tests skip or check
// the "not found" error when a device is missing.

#include <gtest/gtest.h>

#include <atomic>
#include <cstdio>
#include <vector>
#include <mutex>
#include <thread>

#include "src/media_clock.h"
#include "src/wasapi_audio_device_provider.h"
#include "src/wasapi_audio_source.h"
#include "test/audio_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

class WasapiSystemOutputTest : public ::testing::Test {
 protected:
  void SetUp() override { winrt::init_apartment(winrt::apartment_type::multi_threaded); }

  // Starts |source_|, or skips the test if there is no output device.
  bool StartOrSkip() {
    try {
      source_->Start(
          [this](const AudioPacket& packet) {
            std::lock_guard lock(mutex_);
            const int64_t now = QpcNowHns();
            max_age_hns_ = std::max(max_age_hns_, now - packet.time_hns);
            if (packet.frames == 0) {
              ++heartbeats_;
              return;
            }
            frames_ += packet.frames;
            if (!packet.silent) {
              for (uint32_t i = 0; i < packet.frames * 2; ++i) {
                peak_ = std::max(peak_, std::abs(packet.samples[i]));
              }
            }
          },
          [this](const RecorderError&) { ++errors_; });
      return true;
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kAudioUnavailable);
      return false;
    }
  }

  std::unique_ptr<WasapiAudioSource> source_ = WasapiAudioSource::SystemOutput();
  std::mutex mutex_;
  int64_t frames_ = 0;
  int heartbeats_ = 0;
  float peak_ = 0;
  int64_t max_age_hns_ = 0;
  std::atomic<int> errors_{0};
};

}  // namespace

TEST_F(WasapiSystemOutputTest, DeliversPacketsOrHeartbeatsWithCurrentTimestamps) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  Sleep(500);
  source_->Stop();
  std::lock_guard lock(mutex_);
  EXPECT_EQ(source_->format().sample_rate, 48000u);
  EXPECT_EQ(source_->format().channels, 2u);
  // Every 10 ms either audio or a heartbeat.
  EXPECT_GE(frames_ / 480 + heartbeats_, 20);
  // Timestamps are on the QPC clock: never far in the past.
  EXPECT_LT(max_age_hns_, 5'000'000);
  EXPECT_EQ(errors_, 0);
}

TEST_F(WasapiSystemOutputTest, CapturesWhatIsPlayed) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  ASSERT_TRUE(PlayTone(300));
  source_->Stop();
  std::lock_guard lock(mutex_);
  EXPECT_GT(frames_, 48000 * 2 / 10);  // At least 200 ms of the tone.
  EXPECT_GT(peak_, 0.05f) << "Is the output device muted?";
}

TEST_F(WasapiSystemOutputTest, StopIsIdempotentAndRestartable) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  source_->Stop();
  source_->Stop();
  ASSERT_TRUE(StartOrSkip());
  source_->Stop();
}

TEST(WasapiAudioDeviceProviderTest, ListsCaptureDevicesWithTheDefaultFirst) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  const std::vector<AudioDeviceInfo> devices = WasapiAudioDeviceProvider().List();
  int defaults = 0;
  for (const AudioDeviceInfo& device : devices) {
    EXPECT_FALSE(device.id.empty());
    EXPECT_FALSE(device.name.empty());
    defaults += device.is_default;
  }
  EXPECT_LE(defaults, 1);
  if (defaults == 1) EXPECT_TRUE(devices.front().is_default);
  std::printf("  %zu capture device(s)\n", devices.size());
}

TEST(WasapiMicrophoneTest, CapturesTheDefaultMicrophoneOrReportsNone) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  const bool has_microphone = !WasapiAudioDeviceProvider().List().empty();
  auto source = WasapiAudioSource::Microphone(L"");
  std::atomic<int64_t> frames{0};
  std::atomic<int> heartbeats{0};
  try {
    source->Start(
        [&](const AudioPacket& packet) {
          frames += packet.frames;
          heartbeats += packet.frames == 0;
        },
        nullptr);
  } catch (const RecorderErrorException& e) {
    EXPECT_FALSE(has_microphone) << e.error().message;
    EXPECT_EQ(e.error().code, ErrorCode::kAudioDeviceNotFound);
    return;
  }
  ASSERT_TRUE(has_microphone);
  Sleep(500);
  source->Stop();
  // A microphone delivers audio continuously (silence included).
  EXPECT_GT(frames.load(), 48000 / 4);
}

TEST(WasapiMicrophoneTest, UnknownDeviceIsAudioDeviceNotFound) {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
  for (const wchar_t* id : {L"{0.0.1.00000000}.{no-such-device}", L"no-such-device"}) {
    auto source = WasapiAudioSource::Microphone(id);
    try {
      source->Start([](const AudioPacket&) {}, nullptr);
      ADD_FAILURE() << "Start() should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kAudioDeviceNotFound) << e.error().message;
    }
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
