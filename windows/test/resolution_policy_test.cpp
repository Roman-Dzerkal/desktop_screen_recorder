#include <gtest/gtest.h>

#include "src/resolution_policy.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

void ExpectSize(VideoSize actual, uint32_t width, uint32_t height) {
  EXPECT_EQ(actual.width, width);
  EXPECT_EQ(actual.height, height);
}

void ExpectRect(FrameRect actual, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
  EXPECT_EQ(actual.x, x);
  EXPECT_EQ(actual.y, y);
  EXPECT_EQ(actual.width, width);
  EXPECT_EQ(actual.height, height);
}

}  // namespace

TEST(ResolutionPolicyTest, ParsesDartNames) {
  EXPECT_EQ(ParseVideoResolution("original"), VideoResolution::kOriginal);
  EXPECT_EQ(ParseVideoResolution("p720"), VideoResolution::kP720);
  EXPECT_EQ(ParseVideoResolution("p1080"), VideoResolution::kP1080);
  EXPECT_EQ(ParseVideoResolution("p1440"), VideoResolution::kP1440);
  EXPECT_EQ(ParseVideoResolution("p2160"), VideoResolution::kP2160);
  EXPECT_FALSE(ParseVideoResolution("4k").has_value());
}

TEST(ResolutionPolicyTest, OriginalKeepsTheSize) {
  ExpectSize(FitResolution(3841, 2161, VideoResolution::kOriginal), 3841, 2161);
}

TEST(ResolutionPolicyTest, ScalesDownToThePreset) {
  ExpectSize(FitResolution(3840, 2160, VideoResolution::kP1080), 1920, 1080);
  ExpectSize(FitResolution(3840, 2160, VideoResolution::kP720), 1280, 720);
  ExpectSize(FitResolution(2560, 1440, VideoResolution::kP1080), 1920, 1080);
  ExpectSize(FitResolution(7680, 4320, VideoResolution::kP2160), 3840, 2160);
}

TEST(ResolutionPolicyTest, NeverScalesUp) {
  ExpectSize(FitResolution(1920, 1080, VideoResolution::kP1080), 1920, 1080);
  ExpectSize(FitResolution(1280, 720, VideoResolution::kP2160), 1280, 720);
  ExpectSize(FitResolution(801, 601, VideoResolution::kP720), 801, 601);
}

TEST(ResolutionPolicyTest, PortraitIsLimitedLikeLandscape) {
  ExpectSize(FitResolution(1080, 1920, VideoResolution::kP1080), 1080, 1920);
  ExpectSize(FitResolution(2160, 3840, VideoResolution::kP1080), 1080, 1920);
}

TEST(ResolutionPolicyTest, KeepsAspectRatioAndRoundsToEven) {
  // Ultrawide: the long side is the tighter limit. 1440 * 1920 / 3440 = 803.7.
  ExpectSize(FitResolution(3440, 1440, VideoResolution::kP1080), 1920, 802);
  // 4:3: the short side is the tighter limit. 2048 * 1080 / 1536 = 1440.
  ExpectSize(FitResolution(2048, 1536, VideoResolution::kP1080), 1440, 1080);
  // Very thin content never goes below 2 pixels.
  ExpectSize(FitResolution(10000, 3, VideoResolution::kP720), 1280, 2);
}

TEST(ResolutionPolicyTest, FitInsideLetterboxes) {
  // Same aspect ratio: fills the frame.
  ExpectRect(FitInside({3840, 2160}, {1920, 1080}), 0, 0, 1920, 1080);
  // Wider content: bars above and below.
  ExpectRect(FitInside({400, 100}, {200, 200}), 0, 75, 200, 50);
  // Taller content: bars left and right.
  ExpectRect(FitInside({100, 400}, {200, 200}), 75, 0, 50, 200);
  // Smaller content is scaled up to fit.
  ExpectRect(FitInside({10, 10}, {100, 50}), 25, 0, 50, 50);
  ExpectRect(FitInside({0, 10}, {100, 50}), 0, 0, 0, 0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
