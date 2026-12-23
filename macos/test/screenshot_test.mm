// ScreenshotService (the same as Linux's, same tests), the ImageIO encoders
// and the pasteboard.
#include "src/screenshot_service.h"

#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <cerrno>
#include <thread>

#include "src/image_io_encoder.h"
#include "src/pasteboard_clipboard.h"
#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"
#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Records the quality it encodes with.
class FakeEncoder final : public IImageEncoder {
 public:
  explicit FakeEncoder(std::vector<uint32_t>* qualities) : qualities_(qualities) {}
  std::vector<uint8_t> Encode(const BgraImage&, uint32_t quality) const override {
    qualities_->push_back(quality);
    return {'f', 'a', 'k', 'e'};
  }

 private:
  std::vector<uint32_t>* qualities_;
};

class ScreenshotServiceTest : public ::testing::Test {
 protected:
  ScreenshotService Service(ScreenshotService::EncoderFactory encoders = CreateImageEncoder) {
    return ScreenshotService(std::make_unique<FakeFrameGrabber>(grabber_),
                             std::make_shared<FakeClipboard>(clipboard_), std::move(encoders));
  }

  RecorderError TakeError(const std::string& path) {
    try {
      Service().Take({MonitorTarget{}, FileDestination{path}});
    } catch (const RecorderErrorException& e) {
      return e.error();
    }
    ADD_FAILURE() << "should have thrown";
    return {};
  }

  const TempDir dir_;
  std::shared_ptr<FakeFrameGrabber::Control> grabber_ =
      std::make_shared<FakeFrameGrabber::Control>();
  std::shared_ptr<std::vector<BgraImage>> clipboard_ = std::make_shared<std::vector<BgraImage>>();
};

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

TEST_F(ScreenshotServiceTest, WritesOrReplacesTheFile) {
  const std::string path = dir_.File("снимок");
  struct Case {
    ImageFormat format;
    bool (*check)(const std::vector<uint8_t>&);
  };
  for (const auto& [format, check] :
       {Case{ImageFormat::kWebp, IsWebp}, Case{ImageFormat::kJpeg, IsJpeg},
        Case{ImageFormat::kPng, IsPng}}) {
    const ScreenshotResult result =
        Service().Take({MonitorTarget{}, FileDestination{path}, format, 80});
    EXPECT_EQ(result.path, path);
    EXPECT_EQ(result.width, 4u);
    EXPECT_EQ(result.height, 2u);
    EXPECT_TRUE(check(ReadBytes(path)));
  }
  EXPECT_EQ(DecodeImage(ReadBytes(path)).width, 4u) << "Nothing left of the old file";
  EXPECT_TRUE(clipboard_->empty());
}

TEST_F(ScreenshotServiceTest, PassesTheRequestOn) {
  std::vector<ImageFormat> formats;
  std::vector<uint32_t> qualities;
  ScreenshotRequest request{WindowTarget{42}, FileDestination{dir_.File("a.jpg")},
                            ImageFormat::kJpeg, 37};
  request.show_cursor = false;
  request.resolution = VideoResolution::kP720;
  Service([&](ImageFormat format) {
    formats.push_back(format);
    return std::make_unique<FakeEncoder>(&qualities);
  }).Take(request);
  EXPECT_EQ(formats, std::vector{ImageFormat::kJpeg});
  EXPECT_EQ(qualities, std::vector{37u});
  EXPECT_EQ(ReadBytes(dir_.File("a.jpg")), (std::vector<uint8_t>{'f', 'a', 'k', 'e'}));
  ASSERT_EQ(grabber_->calls.size(), 1u);
  EXPECT_EQ(std::get<WindowTarget>(grabber_->calls[0].target).window, 42u);
  EXPECT_FALSE(grabber_->calls[0].show_cursor);
  EXPECT_EQ(grabber_->calls[0].resolution, VideoResolution::kP720);
}

TEST_F(ScreenshotServiceTest, ClipboardGetsTheImageAndNoPath) {
  const ScreenshotResult result = Service().Take({MonitorTarget{}, ClipboardDestination{}});
  EXPECT_FALSE(result.path);
  EXPECT_EQ(result.width, 4u);
  ASSERT_EQ(clipboard_->size(), 1u);
  EXPECT_EQ(clipboard_->front().pixels, grabber_->image.pixels);
}

TEST_F(ScreenshotServiceTest, FilesThatCannotBeWrittenAreFileAccessDenied) {
  const RecorderError missing = TakeError(dir_.File("missing/a.png"));
  EXPECT_EQ(missing.code, ErrorCode::kFileAccessDenied);
  EXPECT_EQ(missing.hresult, ENOENT);
  EXPECT_EQ(TakeError(dir_.File("")).code, ErrorCode::kFileAccessDenied);  // A directory.
}

TEST_F(ScreenshotServiceTest, AFailedScreenshotKeepsTheOldFile) {
  const std::string path = dir_.File("a.png");
  Service().Take({MonitorTarget{}, FileDestination{path}});
  grabber_->error = RecorderError{ErrorCode::kWindowNotFound, "gone", std::nullopt};
  EXPECT_EQ(TakeError(path).code, ErrorCode::kWindowNotFound);
  EXPECT_TRUE(IsPng(ReadBytes(path)));
}

TEST(ImageIoEncoderTest, PngKeepsEveryPixel) {
  for (const auto& [width, height] : {std::pair{1u, 1u}, {2u, 3u}, {33u, 17u}, {64u, 48u}}) {
    const BgraImage image = Gradient(width, height);
    const std::vector<uint8_t> bytes = PngImageEncoder().Encode(image, 1);
    ASSERT_TRUE(IsPng(bytes));
    const BgraImage decoded = DecodeImage(bytes);
    ASSERT_EQ(decoded.width, width);
    ASSERT_EQ(decoded.height, height);
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) {
        ASSERT_TRUE(Near(PixelOf(decoded, x, y), PixelOf(image, x, y), 0)) << x << "," << y;
      }
    }
  }
}

TEST(ImageIoEncoderTest, JpegHasTheRightColorsAndSize) {
  for (const Rgb color : {Rgb{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}, {0, 0, 0}}) {
    const BgraImage image =
        SolidImage(35, 21, static_cast<uint8_t>(color.b), static_cast<uint8_t>(color.g),
                   static_cast<uint8_t>(color.r));
    const std::vector<uint8_t> bytes = JpegImageEncoder().Encode(image, 90);
    ASSERT_TRUE(IsJpeg(bytes));
    const BgraImage decoded = DecodeImage(bytes);
    ASSERT_EQ(decoded.width, 35u);
    ASSERT_EQ(decoded.height, 21u);
    EXPECT_TRUE(Near(PixelOf(decoded, 17, 10), color, 4)) << color.r << color.g << color.b;
  }
}

TEST(ImageIoEncoderTest, JpegQualityChangesTheSize) {
  const BgraImage image = Gradient(640, 480);
  const JpegImageEncoder encoder;
  EXPECT_LT(encoder.Encode(image, 10).size() * 2, encoder.Encode(image, 95).size());
}

TEST(ImageIoEncoderTest, EachFormatHasItsEncoder) {
  const BgraImage image = SolidImage(16, 16, 1, 2, 3);
  EXPECT_TRUE(IsPng(CreateImageEncoder(ImageFormat::kPng)->Encode(image, 80)));
  EXPECT_TRUE(IsJpeg(CreateImageEncoder(ImageFormat::kJpeg)->Encode(image, 80)));
  const std::vector<uint8_t> webp = CreateImageEncoder(ImageFormat::kWebp)->Encode(image, 80);
  EXPECT_TRUE(IsWebp(webp));
  EXPECT_EQ(DecodeImage(webp).width, 16u);
}

// Puts an image on the real pasteboard from another thread and reads it back
// as PNG and TIFF; what was there before is put back.
TEST(PasteboardClipboardTest, OffersPngAndTiff) {
  NSPasteboard* pasteboard = NSPasteboard.generalPasteboard;
  NSMutableArray<NSPasteboardItem*>* saved = [NSMutableArray array];
  for (NSPasteboardItem* item in pasteboard.pasteboardItems) {
    NSPasteboardItem* copy = [[NSPasteboardItem alloc] init];
    for (NSPasteboardType type in item.types) {
      if (NSData* data = [item dataForType:type]) [copy setData:data forType:type];
    }
    [saved addObject:copy];
  }

  const BgraImage image = Gradient(33, 17);
  std::thread([&] { PasteboardClipboard().SetImage(image); }).join();
  NSData* png = [pasteboard dataForType:NSPasteboardTypePNG];
  NSData* tiff = [pasteboard dataForType:NSPasteboardTypeTIFF];
  ASSERT_TRUE(png);
  ASSERT_TRUE(tiff);
  const auto* bytes = static_cast<const uint8_t*>(png.bytes);
  const BgraImage decoded = DecodeImage({bytes, bytes + png.length});
  ASSERT_EQ(decoded.width, 33u);
  ASSERT_EQ(decoded.height, 17u);
  EXPECT_TRUE(Near(PixelOf(decoded, 20, 10), PixelOf(image, 20, 10), 0));

  [pasteboard clearContents];
  if (saved.count > 0) [pasteboard writeObjects:saved];
}

}  // namespace test
}  // namespace desktop_screen_recorder
