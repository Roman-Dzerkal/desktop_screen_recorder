// Captures the real default output device. Skipped without one.

#include <gtest/gtest.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "src/media_clock.h"
#include "src/wasapi_loopback_source.h"
#include "test/audio_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

class WasapiLoopbackSourceTest : public ::testing::Test {
 protected:
  void SetUp() override { winrt::init_apartment(winrt::apartment_type::multi_threaded); }

  // Starts |source_|, or skips the test if there is no output device.
  bool StartOrSkip() {
    try {
      source_.Start(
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

  WasapiLoopbackSource source_;
  std::mutex mutex_;
  int64_t frames_ = 0;
  int heartbeats_ = 0;
  float peak_ = 0;
  int64_t max_age_hns_ = 0;
  std::atomic<int> errors_{0};
};

}  // namespace

TEST_F(WasapiLoopbackSourceTest, DeliversPacketsOrHeartbeatsWithCurrentTimestamps) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  Sleep(500);
  source_.Stop();
  std::lock_guard lock(mutex_);
  EXPECT_EQ(source_.format().sample_rate, 48000u);
  EXPECT_EQ(source_.format().channels, 2u);
  // Every 10 ms either audio or a heartbeat.
  EXPECT_GE(frames_ / 480 + heartbeats_, 20);
  // Timestamps are on the QPC clock: never far in the past.
  EXPECT_LT(max_age_hns_, 5'000'000);
  EXPECT_EQ(errors_, 0);
}

TEST_F(WasapiLoopbackSourceTest, CapturesWhatIsPlayed) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  ASSERT_TRUE(PlayTone(300));
  source_.Stop();
  std::lock_guard lock(mutex_);
  EXPECT_GT(frames_, 48000 * 2 / 10);  // At least 200 ms of the tone.
  EXPECT_GT(peak_, 0.05f) << "Is the output device muted?";
}

TEST_F(WasapiLoopbackSourceTest, StopIsIdempotentAndRestartable) {
  if (!StartOrSkip()) GTEST_SKIP() << "No audio output device.";
  source_.Stop();
  source_.Stop();
  ASSERT_TRUE(StartOrSkip());
  source_.Stop();
}

}  // namespace test
}  // namespace desktop_screen_recorder
