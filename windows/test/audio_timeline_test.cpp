#include <gtest/gtest.h>

#include <vector>

#include "src/audio_timeline.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr AudioFormat kFormat{48000, 2};
constexpr int64_t kStart = 1'000'000'000;  // Arbitrary QPC time.

// 100 ns time of frame |frame| after kStart.
int64_t At(int64_t frame) { return kStart + frame * 10'000'000 / kFormat.sample_rate; }

class AudioTimelineTest : public ::testing::Test {
 protected:
  AudioTimeline timeline_{kFormat, kStart,
                          [this](const float* samples, uint32_t frames, int64_t position) {
                            EXPECT_EQ(position, static_cast<int64_t>(track_.size() / 2));
                            EXPECT_LE(frames, AudioTimeline::kMaxChunkFrames);
                            track_.insert(track_.end(), samples, samples + frames * 2);
                          }};
  std::vector<float> track_;  // Interleaved stereo.

  // Pushes |frames| frames of |value| starting at frame |at|.
  void Push(int64_t at, uint32_t frames, float value, bool silent = false) {
    std::vector<float> samples(frames * 2, value);
    timeline_.Push({samples.data(), frames, At(at), silent});
  }

  float FrameValue(int64_t frame) const { return track_[frame * 2]; }
};

}  // namespace

TEST_F(AudioTimelineTest, WritesContinuousPacketsBackToBack) {
  Push(0, 480, 0.5f);
  Push(480, 480, 0.25f);
  ASSERT_EQ(timeline_.position(), 960);
  EXPECT_EQ(FrameValue(0), 0.5f);
  EXPECT_EQ(FrameValue(479), 0.5f);
  EXPECT_EQ(FrameValue(480), 0.25f);
}

TEST_F(AudioTimelineTest, IgnoresSmallTimestampJitter) {
  Push(0, 480, 0.5f);
  Push(480 + 200, 480, 0.25f);  // ~4 ms late: still back to back.
  Push(960 - 300, 480, 0.75f);  // ~6 ms early: still back to back.
  EXPECT_EQ(timeline_.position(), 1440);
  EXPECT_EQ(FrameValue(480), 0.25f);
  EXPECT_EQ(FrameValue(960), 0.75f);
}

TEST_F(AudioTimelineTest, FillsGapsWithSilence) {
  Push(0, 480, 0.5f);
  Push(48000, 480, 0.25f);  // One second later.
  ASSERT_EQ(timeline_.position(), 48480);
  EXPECT_EQ(FrameValue(479), 0.5f);
  EXPECT_EQ(FrameValue(480), 0.0f);
  EXPECT_EQ(FrameValue(47999), 0.0f);
  EXPECT_EQ(FrameValue(48000), 0.25f);
}

TEST_F(AudioTimelineTest, StartsWithSilenceWhenTheFirstPacketIsLate) {
  Push(4800, 480, 0.5f);  // 100 ms after the start.
  ASSERT_EQ(timeline_.position(), 5280);
  EXPECT_EQ(FrameValue(0), 0.0f);
  EXPECT_EQ(FrameValue(4800), 0.5f);
}

TEST_F(AudioTimelineTest, DropsAudioFromBeforeTheStart) {
  Push(-4800, 480, 0.9f);        // Entirely before the start.
  Push(-240 - 4800, 5280, 0.5f);  // Ends 240 frames after the start.
  EXPECT_EQ(timeline_.position(), 240);
  EXPECT_EQ(FrameValue(0), 0.5f);
}

TEST_F(AudioTimelineTest, DropsOverlappingAudio) {
  Push(0, 4800, 0.5f);
  Push(2400, 4800, 0.25f);  // Half of it is already covered.
  ASSERT_EQ(timeline_.position(), 7200);
  EXPECT_EQ(FrameValue(4799), 0.5f);
  EXPECT_EQ(FrameValue(4800), 0.25f);
}

TEST_F(AudioTimelineTest, SilentPacketsAreWrittenAsZeros) {
  Push(0, 480, 0.5f, /*silent=*/true);
  ASSERT_EQ(timeline_.position(), 480);
  EXPECT_EQ(FrameValue(0), 0.0f);
}

TEST_F(AudioTimelineTest, HeartbeatsFillSilenceBehindTheirTime) {
  // At 1 s, everything up to 1 s minus the lag is known to be silent.
  timeline_.Push({nullptr, 0, At(48000), true});
  const int64_t lag_frames = AudioTimeline::kHeartbeatLagHns * 48000 / 10'000'000;
  EXPECT_EQ(timeline_.position(), 48000 - lag_frames);
  // A packet that arrives later for that window still fits after it.
  Push(48000 - lag_frames, 480, 0.5f);
  EXPECT_EQ(FrameValue(48000 - lag_frames), 0.5f);
  // An early heartbeat writes nothing.
  timeline_.Push({nullptr, 0, At(100), true});
  EXPECT_EQ(timeline_.position(), 48000 - lag_frames + 480);
}

TEST_F(AudioTimelineTest, FinishPadsToTheDurationAndIgnoresLaterPackets) {
  Push(0, 480, 0.5f);
  timeline_.Finish(20'000'000);  // 2 s.
  EXPECT_EQ(timeline_.position(), 96000);
  Push(96000, 480, 0.5f);
  timeline_.Push({nullptr, 0, At(200000), true});
  EXPECT_EQ(timeline_.position(), 96000);
}

TEST_F(AudioTimelineTest, FinishDoesNotTruncate) {
  Push(0, 4800, 0.5f);
  timeline_.Finish(500'000);  // 50 ms, shorter than what was written.
  EXPECT_EQ(timeline_.position(), 4800);
}

}  // namespace test
}  // namespace desktop_screen_recorder
