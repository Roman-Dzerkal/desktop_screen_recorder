#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>

#include "src/fallback_video_encoder.h"
#include "src/recorder_error.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Records calls; Open() throws |open_error| if set.
class FakeEncoder final : public IMediaEncoder {
 public:
  FakeEncoder(std::wstring name, std::optional<ErrorCode> open_error = std::nullopt)
      : name_(std::move(name)), open_error_(open_error) {}

  VideoSize Open(const VideoEncoderConfig& config) override {
    if (open_error_) throw RecorderErrorException(*open_error_, "fake open failure");
    return {config.width, config.height};
  }
  void WriteFrame(ID3D11Texture2D*, int64_t, int64_t) override { ++frames; }
  void Finalize() override { ++finalized; }
  EncoderInfo info() const override { return {name_ == L"gpu", name_}; }
  void WriteAudio(const float*, uint32_t, int64_t) override { ++audio; }

  int frames = 0;
  int finalized = 0;
  int audio = 0;

 private:
  std::wstring name_;
  std::optional<ErrorCode> open_error_;
};

const VideoEncoderConfig kConfig{L"video.mp4", 640, 360, 30, 1'000'000};

}  // namespace

TEST(FallbackVideoEncoderTest, UsesThePrimaryWhenItOpens) {
  bool fallback_created = false;
  FallbackVideoEncoder encoder(std::make_unique<FakeEncoder>(L"gpu"), [&] {
    fallback_created = true;
    return std::make_unique<FakeEncoder>(L"software");
  });
  encoder.Open(kConfig);
  encoder.WriteFrame(nullptr, 0, 1);
  encoder.Finalize();
  EXPECT_FALSE(fallback_created);
  EXPECT_FALSE(encoder.fell_back());
  EXPECT_TRUE(encoder.info().hardware);
  EXPECT_EQ(encoder.info().name, L"gpu");
}

TEST(FallbackVideoEncoderTest, FallsBackWhenThePrimaryIsUnavailable) {
  FakeEncoder* fallback = nullptr;
  FallbackVideoEncoder encoder(
      std::make_unique<FakeEncoder>(L"gpu", ErrorCode::kEncoderUnavailable), [&] {
        auto created = std::make_unique<FakeEncoder>(L"software");
        fallback = created.get();
        return created;
      });
  const VideoSize size = encoder.Open(kConfig);
  EXPECT_EQ(size.width, 640u);
  EXPECT_TRUE(encoder.fell_back());
  EXPECT_FALSE(encoder.info().hardware);
  EXPECT_EQ(encoder.info().name, L"software");

  ASSERT_NE(fallback, nullptr);
  encoder.WriteFrame(nullptr, 0, 1);
  encoder.WriteAudio(nullptr, 0, 0);
  encoder.Finalize();
  EXPECT_EQ(fallback->frames, 1);
  EXPECT_EQ(fallback->audio, 1);
  EXPECT_EQ(fallback->finalized, 1);
}

TEST(FallbackVideoEncoderTest, OtherErrorsAreNotHidden) {
  bool fallback_created = false;
  FallbackVideoEncoder encoder(
      std::make_unique<FakeEncoder>(L"gpu", ErrorCode::kInvalidOutputPath), [&] {
        fallback_created = true;
        return std::make_unique<FakeEncoder>(L"software");
      });
  try {
    encoder.Open(kConfig);
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath);
  }
  EXPECT_FALSE(fallback_created);
}

TEST(FallbackVideoEncoderTest, CallsBeforeOpenFail) {
  FallbackVideoEncoder encoder(std::make_unique<FakeEncoder>(L"gpu"), nullptr);
  EXPECT_THROW(encoder.WriteFrame(nullptr, 0, 1), RecorderErrorException);
  EXPECT_THROW(encoder.WriteAudio(nullptr, 0, 0), RecorderErrorException);
  EXPECT_THROW(encoder.Finalize(), RecorderErrorException);
  EXPECT_FALSE(encoder.info().hardware);
}

}  // namespace test
}  // namespace desktop_screen_recorder
