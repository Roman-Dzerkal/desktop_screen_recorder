#include <gtest/gtest.h>
#include <webp/decode.h>

#include <cstdlib>
#include <random>

#include "src/image_encoder.h"
#include "src/webp_image_encoder.h"
#include "src/wic_image_encoder.h"
#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

class ImageEncoderTest : public ::testing::Test {
 protected:
  void SetUp() override { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
};

BgraImage NoiseImage(uint32_t size) {
  BgraImage image = SolidImage(size, size, 0, 0, 0);
  std::mt19937 random(42);
  for (size_t i = 0; i < image.pixels.size(); i += 4) {
    for (int c = 0; c < 3; ++c) image.pixels[i + c] = static_cast<uint8_t>(random());
  }
  return image;
}

void ExpectColorNear(const BgraImage& image, uint8_t b, uint8_t g, uint8_t r, int tolerance) {
  const uint8_t* center = image.pixels.data() +
                          (size_t{image.height / 2} * image.width + image.width / 2) * 4;
  EXPECT_NEAR(center[0], b, tolerance);
  EXPECT_NEAR(center[1], g, tolerance);
  EXPECT_NEAR(center[2], r, tolerance);
}

}  // namespace

TEST_F(ImageEncoderTest, PngKeepsEveryPixel) {
  BgraImage image = NoiseImage(7);
  const BgraImage decoded = DecodeWithWic(WicImageEncoder::Png()->Encode(image, 1));
  ASSERT_EQ(decoded.width, 7u);
  ASSERT_EQ(decoded.height, 7u);
  EXPECT_EQ(decoded.pixels, image.pixels);
}

TEST_F(ImageEncoderTest, JpegKeepsSizeAndColor) {
  const std::vector<uint8_t> bytes =
      WicImageEncoder::Jpeg()->Encode(SolidImage(64, 32, 40, 120, 200), 90);
  ASSERT_TRUE(IsJpeg(bytes));
  const BgraImage decoded = DecodeWithWic(bytes);
  EXPECT_EQ(decoded.width, 64u);
  EXPECT_EQ(decoded.height, 32u);
  ExpectColorNear(decoded, 40, 120, 200, 6);
}

TEST_F(ImageEncoderTest, JpegQualityChangesTheSize) {
  const BgraImage image = NoiseImage(128);
  auto jpeg = WicImageEncoder::Jpeg();
  EXPECT_LT(jpeg->Encode(image, 10).size() * 2, jpeg->Encode(image, 95).size());
}

TEST_F(ImageEncoderTest, WebpKeepsSizeAndColor) {
  const std::vector<uint8_t> bytes = WebpImageEncoder().Encode(SolidImage(64, 32, 40, 120, 200), 90);
  ASSERT_TRUE(IsWebp(bytes));
  int width = 0;
  int height = 0;
  uint8_t* pixels = WebPDecodeBGRA(bytes.data(), bytes.size(), &width, &height);
  ASSERT_NE(pixels, nullptr);
  BgraImage decoded{static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                    std::vector<uint8_t>(pixels, pixels + size_t{64} * 32 * 4)};
  WebPFree(pixels);
  EXPECT_EQ(width, 64);
  EXPECT_EQ(height, 32);
  ExpectColorNear(decoded, 40, 120, 200, 8);
}

TEST_F(ImageEncoderTest, WebpQualityChangesTheSize) {
  const BgraImage image = NoiseImage(128);
  WebpImageEncoder webp;
  EXPECT_LT(webp.Encode(image, 10).size() * 2, webp.Encode(image, 95).size());
}

TEST_F(ImageEncoderTest, WebpRejectsImagesLargerThanItsLimit) {
  try {
    WebpImageEncoder().Encode(SolidImage(WebpImageEncoder::kMaxDimension + 1, 2, 0, 0, 0), 90);
    FAIL() << "Expected an exception.";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidImageFormat);
  }
}

TEST_F(ImageEncoderTest, CreateImageEncoderPicksTheFormat) {
  const BgraImage image = SolidImage(8, 8, 1, 2, 3);
  EXPECT_TRUE(IsPng(CreateImageEncoder(ImageFormat::kPng)->Encode(image, 90)));
  EXPECT_TRUE(IsJpeg(CreateImageEncoder(ImageFormat::kJpeg)->Encode(image, 90)));
  EXPECT_TRUE(IsWebp(CreateImageEncoder(ImageFormat::kWebp)->Encode(image, 90)));
}

}  // namespace test
}  // namespace desktop_screen_recorder
