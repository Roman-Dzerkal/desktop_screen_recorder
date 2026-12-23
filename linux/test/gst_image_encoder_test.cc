#include "src/gst_image_encoder.h"

#include <gtest/gtest.h>

#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Every pixel differs from its neighbors; odd sizes need padded rows.
BgraImage Gradient(uint32_t width, uint32_t height) {
  BgraImage image = SolidImage(width, height, 0, 0, 0);
  for (uint32_t y = 0; y < height; ++y) {
    for (uint32_t x = 0; x < width; ++x) {
      uint8_t* pixel = image.pixels.data() + size_t{y} * image.stride() + size_t{x} * 4;
      pixel[0] = static_cast<uint8_t>(x * 3);
      pixel[1] = static_cast<uint8_t>(y * 5);
      pixel[2] = static_cast<uint8_t>(x + y);
    }
  }
  return image;
}

}  // namespace

TEST(GstImageEncoderTest, PngKeepsEveryPixel) {
  for (const auto& [width, height] : {std::pair{1u, 1u}, {2u, 3u}, {33u, 17u}, {64u, 48u}}) {
    const BgraImage image = Gradient(width, height);
    const std::vector<uint8_t> bytes = PngImageEncoder().Encode(image, 1);
    ASSERT_TRUE(IsPng(bytes));
    const BgraImage decoded = DecodeImage(bytes, "pngdec");
    ASSERT_EQ(decoded.width, width);
    ASSERT_EQ(decoded.height, height);
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        ASSERT_TRUE(Near(PixelOf(decoded, x, y), PixelOf(image, x, y), 0)) << x << "," << y;
      }
    }
  }
}

TEST(GstImageEncoderTest, JpegHasTheRightColorsAndSize) {
  for (const Rgb color : {Rgb{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}, {0, 0, 0}}) {
    const BgraImage image =
        SolidImage(35, 21, static_cast<uint8_t>(color.b), static_cast<uint8_t>(color.g),
                   static_cast<uint8_t>(color.r));
    const std::vector<uint8_t> bytes = JpegImageEncoder().Encode(image, 90);
    ASSERT_TRUE(IsJpeg(bytes));
    const BgraImage decoded = DecodeImage(bytes, "jpegdec");
    ASSERT_EQ(decoded.width, 35u);
    ASSERT_EQ(decoded.height, 21u);
    EXPECT_TRUE(Near(PixelOf(decoded, 17, 10), color, 4)) << color.r << color.g << color.b;
  }
}

TEST(GstImageEncoderTest, JpegQualityChangesTheSize) {
  const BgraImage image = Gradient(640, 480);
  const JpegImageEncoder encoder;
  EXPECT_LT(encoder.Encode(image, 10).size() * 2, encoder.Encode(image, 95).size());
}

TEST(GstImageEncoderTest, EachFormatHasItsEncoder) {
  const BgraImage image = SolidImage(16, 16, 1, 2, 3);
  EXPECT_TRUE(IsPng(CreateImageEncoder(ImageFormat::kPng)->Encode(image, 80)));
  EXPECT_TRUE(IsJpeg(CreateImageEncoder(ImageFormat::kJpeg)->Encode(image, 80)));
  EXPECT_TRUE(IsWebp(CreateImageEncoder(ImageFormat::kWebp)->Encode(image, 80)));
}

}  // namespace test
}  // namespace desktop_screen_recorder
