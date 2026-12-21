#include <gtest/gtest.h>

#include <tuple>

#include "src/bitrate_policy.h"

namespace desktop_screen_recorder {
namespace test {

TEST(BitratePolicyTest, ParsesDartNames) {
  EXPECT_EQ(ParseVideoQuality("low"), VideoQuality::kLow);
  EXPECT_EQ(ParseVideoQuality("medium"), VideoQuality::kMedium);
  EXPECT_EQ(ParseVideoQuality("high"), VideoQuality::kHigh);
  EXPECT_FALSE(ParseVideoQuality("ultra").has_value());
  EXPECT_FALSE(ParseVideoQuality("").has_value());
}

TEST(BitratePolicyTest, MediumKeepsTheV010Bitrate) {
  // 0.15 bits per pixel, as in 0.1.0.
  EXPECT_EQ(BitrateFor(VideoQuality::kMedium, 1920, 1080, 30), 9'331'200u);
}

TEST(BitratePolicyTest, PresetsUseTheirBitsPerPixel) {
  EXPECT_EQ(BitrateFor(VideoQuality::kLow, 1920, 1080, 30), 4'976'640u);   // 0.08
  EXPECT_EQ(BitrateFor(VideoQuality::kHigh, 1920, 1080, 30), 15'552'000u); // 0.25
}

TEST(BitratePolicyTest, ClampsToPresetLimits) {
  EXPECT_EQ(BitrateFor(VideoQuality::kLow, 320, 240, 15), 1'000'000u);
  EXPECT_EQ(BitrateFor(VideoQuality::kMedium, 320, 240, 15), 2'000'000u);
  EXPECT_EQ(BitrateFor(VideoQuality::kHigh, 320, 240, 15), 3'000'000u);
  EXPECT_EQ(BitrateFor(VideoQuality::kLow, 7680, 4320, 60), 20'000'000u);
  EXPECT_EQ(BitrateFor(VideoQuality::kMedium, 7680, 4320, 60), 40'000'000u);
  EXPECT_EQ(BitrateFor(VideoQuality::kHigh, 7680, 4320, 60), 60'000'000u);
}

TEST(BitratePolicyTest, HigherQualityAlwaysMeansHigherBitrate) {
  const std::tuple<uint32_t, uint32_t, uint32_t> sizes[] = {
      {320, 240, 15},   {1280, 720, 24},  {1920, 1080, 30},
      {2560, 1440, 60}, {3840, 2160, 30}, {7680, 4320, 60},
  };
  for (const auto& [width, height, fps] : sizes) {
    SCOPED_TRACE(testing::Message() << width << "x" << height << "@" << fps);
    const uint32_t low = BitrateFor(VideoQuality::kLow, width, height, fps);
    const uint32_t medium = BitrateFor(VideoQuality::kMedium, width, height, fps);
    const uint32_t high = BitrateFor(VideoQuality::kHigh, width, height, fps);
    EXPECT_LT(low, medium);
    EXPECT_LT(medium, high);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
