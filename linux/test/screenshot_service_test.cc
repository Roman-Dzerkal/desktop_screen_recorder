#include "src/screenshot_service.h"

#include <gtest/gtest.h>

#include <cerrno>
#include <filesystem>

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
  EXPECT_EQ(DecodeImage(ReadBytes(path), "pngdec").width, 4u) << "Nothing left of the old file";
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
  EXPECT_EQ(TakeError("/dev/full").hresult, ENOSPC);
}

TEST_F(ScreenshotServiceTest, AFailedScreenshotKeepsTheOldFile) {
  const std::string path = dir_.File("a.png");
  Service().Take({MonitorTarget{}, FileDestination{path}});
  grabber_->error = RecorderError{ErrorCode::kWindowNotFound, "gone", std::nullopt};
  EXPECT_EQ(TakeError(path).code, ErrorCode::kWindowNotFound);
  EXPECT_TRUE(IsPng(ReadBytes(path)));
}

}  // namespace test
}  // namespace desktop_screen_recorder
