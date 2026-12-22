#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "src/screenshot_service.h"
#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Records the format it was created for and the quality it encodes with.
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
  void SetUp() override { winrt::init_apartment(winrt::apartment_type::multi_threaded); }

  ScreenshotService Service(ScreenshotService::EncoderFactory encoders = CreateImageEncoder) {
    return ScreenshotService(std::make_unique<FakeFrameGrabber>(grabber_),
                             std::make_unique<FakeClipboard>(clipboard_), std::move(encoders));
  }

  std::shared_ptr<FakeFrameGrabber::Control> grabber_ =
      std::make_shared<FakeFrameGrabber::Control>();
  std::shared_ptr<std::vector<BgraImage>> clipboard_ = std::make_shared<std::vector<BgraImage>>();
};

ErrorCode CodeOf(const std::function<void()>& action) {
  try {
    action();
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
  ADD_FAILURE() << "Expected an exception.";
  return ErrorCode::kRecordingFailed;
}

}  // namespace

TEST_F(ScreenshotServiceTest, WritesAFileInEachFormat) {
  struct Case {
    ImageFormat format;
    const wchar_t* name;
    bool (*check)(const std::vector<uint8_t>&);
  };
  for (const Case& c : {Case{ImageFormat::kPng, L"shot.png", IsPng},
                        Case{ImageFormat::kJpeg, L"shot.jpg", IsJpeg},
                        Case{ImageFormat::kWebp, L"shot.webp", IsWebp}}) {
    TempFile file(c.name);
    const ScreenshotResult result =
        Service().Take({MonitorTarget{}, FileDestination{file.path()}, c.format, 80});
    EXPECT_EQ(result.path, file.path());
    EXPECT_EQ(result.width, 4u);
    EXPECT_EQ(result.height, 2u);
    EXPECT_TRUE(c.check(ReadFileBytes(file.path())));
  }
  EXPECT_TRUE(clipboard_->empty());
}

TEST_F(ScreenshotServiceTest, ReplacesAnExistingFile) {
  TempFile file(L"replace.png");
  Service().Take({MonitorTarget{}, FileDestination{file.path()}, ImageFormat::kWebp});
  Service().Take({MonitorTarget{}, FileDestination{file.path()}, ImageFormat::kPng});
  EXPECT_TRUE(IsPng(ReadFileBytes(file.path())));
}

TEST_F(ScreenshotServiceTest, PassesFormatAndQualityToTheEncoder) {
  std::vector<ImageFormat> formats;
  std::vector<uint32_t> qualities;
  TempFile file(L"fake.jpg");
  Service([&](ImageFormat format) {
    formats.push_back(format);
    return std::make_unique<FakeEncoder>(&qualities);
  }).Take({MonitorTarget{}, FileDestination{file.path()}, ImageFormat::kJpeg, 37});
  EXPECT_EQ(formats, std::vector<ImageFormat>{ImageFormat::kJpeg});
  EXPECT_EQ(qualities, std::vector<uint32_t>{37});
  EXPECT_EQ(ReadFileBytes(file.path()), (std::vector<uint8_t>{'f', 'a', 'k', 'e'}));
}

TEST_F(ScreenshotServiceTest, ClipboardGetsTheImageAndNoPath) {
  const ScreenshotResult result =
      Service().Take({MonitorTarget{}, ClipboardDestination{}, ImageFormat::kWebp});
  EXPECT_FALSE(result.path.has_value());
  EXPECT_EQ(result.width, 4u);
  ASSERT_EQ(clipboard_->size(), 1u);
  EXPECT_EQ(clipboard_->front().pixels, grabber_->image.pixels);
}

TEST_F(ScreenshotServiceTest, PassesSourceCursorAndResolutionToTheGrabber) {
  ScreenshotRequest request{WindowTarget{reinterpret_cast<HWND>(42)}, ClipboardDestination{}};
  request.show_cursor = false;
  request.resolution = VideoResolution::kP720;
  Service().Take(request);
  ASSERT_EQ(grabber_->calls.size(), 1u);
  const GrabCall& call = grabber_->calls.front();
  ASSERT_TRUE(std::holds_alternative<WindowTarget>(call.target));
  EXPECT_EQ(std::get<WindowTarget>(call.target).window, reinterpret_cast<HWND>(42));
  EXPECT_FALSE(call.show_cursor);
  EXPECT_EQ(call.resolution, VideoResolution::kP720);
}

TEST_F(ScreenshotServiceTest, UnwritablePathIsFileAccessDenied) {
  TempFile file(L"missing_dir\\shot.png");
  EXPECT_EQ(CodeOf([&] {
              Service().Take({MonitorTarget{}, FileDestination{file.path()}});
            }),
            ErrorCode::kFileAccessDenied);
}

TEST_F(ScreenshotServiceTest, GrabberErrorsAreRethrown) {
  grabber_->error = RecorderError{ErrorCode::kWindowNotFound, "gone", std::nullopt};
  TempFile file(L"never.png");
  EXPECT_EQ(CodeOf([&] {
              Service().Take({MonitorTarget{}, FileDestination{file.path()}});
            }),
            ErrorCode::kWindowNotFound);
  EXPECT_TRUE(ReadFileBytes(file.path()).empty());
}

}  // namespace test
}  // namespace desktop_screen_recorder
