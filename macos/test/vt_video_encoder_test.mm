#include "src/vt_video_encoder.h"

#include <gtest/gtest.h>

#include <cerrno>

#include "src/media_time.h"
#include "test/fake_capture.h"
#include "test/temp_dir.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

constexpr int64_t kFrameHns = kHnsPerSecond / 30;

// Encodes |frames| frames of one color at 30 fps.
EncoderInfo Encode(const std::string& path, bool hardware, int frames, VideoSize size = {320, 240}) {
  VtVideoEncoder encoder;
  encoder.Open({path, size, 30, 2'000'000, hardware});
  const auto frame = MakeNv12Frame(size.width, size.height, 81, 90, 240);  // BT.709 red.
  for (int i = 0; i < frames; ++i) encoder.WriteFrame(frame.get(), i * kFrameHns, kFrameHns);
  encoder.Finalize();
  return encoder.info();
}

class VtVideoEncoderTest : public ::testing::TestWithParam<bool> {};

TEST_P(VtVideoEncoderTest, WritesAnH264FileOfTheFramesTimeline) {
  TempDir dir;
  const std::string path = dir.File("Видео é.mp4");
  const EncoderInfo info = Encode(path, GetParam(), 45);
  EXPECT_EQ(info.hardware, GetParam());
  EXPECT_FALSE(info.name.empty());
  printf("encoder: %s (%s)\n", info.name.c_str(), info.hardware ? "hardware" : "software");

  const VideoFileInfo file = ReadVideoFile(path);
  ASSERT_TRUE(file.readable);
  EXPECT_EQ(file.codec, "avc1");
  EXPECT_EQ(file.width, 320);
  EXPECT_EQ(file.height, 240);
  EXPECT_NEAR(file.duration, 1.5, 0.001);
  EXPECT_EQ(file.frames, 45);
  EXPECT_EQ(file.matrix, "ITU_R_709_2");
  // The color survives encoding within a few levels.
  EXPECT_NEAR(file.y, 81, 3);
  EXPECT_NEAR(file.cb, 90, 3);
  EXPECT_NEAR(file.cr, 240, 3);
}

TEST_P(VtVideoEncoderTest, OneFrameIsAValidFile) {
  TempDir dir;
  Encode(dir.File("one.mp4"), GetParam(), 1);
  const VideoFileInfo file = ReadVideoFile(dir.File("one.mp4"));
  EXPECT_EQ(file.frames, 1);
  EXPECT_NEAR(file.duration, 1.0 / 30, 0.001);
}

// The sizes of large Mac displays at their original resolution: 4K, 5K
// (Studio Display), 6K (Pro Display XDR), 8K.
TEST_P(VtVideoEncoderTest, EncodesTheSizesOfLargeDisplays) {
  for (const VideoSize size : {VideoSize{3840, 2160}, VideoSize{5120, 2880}, VideoSize{6016, 3384},
                               VideoSize{7680, 4320}}) {
    TempDir dir;
    try {
      const EncoderInfo info = Encode(dir.File("big.mp4"), GetParam(), 3, size);
      const VideoFileInfo file = ReadVideoFile(dir.File("big.mp4"));
      printf("%ux%u: %s, %d frames\n", size.width, size.height, info.name.c_str(), file.frames);
      EXPECT_EQ(file.width, static_cast<int>(size.width));
      EXPECT_EQ(file.frames, 3);
    } catch (const RecorderErrorException& e) {
      ADD_FAILURE() << size.width << "x" << size.height << ": " << e.what() << " "
                    << e.error().message << " (" << e.error().hresult.value_or(0) << ")";
    }
  }
}

INSTANTIATE_TEST_SUITE_P(Encoders, VtVideoEncoderTest, ::testing::Values(false, true),
                         [](const auto& info) { return info.param ? "Hardware" : "Software"; });

TEST(VtVideoEncoderErrorsTest, ReplacesAnExistingFile) {
  TempDir dir;
  const std::string path = dir.File("a.mp4");
  Encode(path, false, 3);
  Encode(path, false, 6);
  EXPECT_EQ(ReadVideoFile(path).frames, 6);
}

TEST(VtVideoEncoderErrorsTest, AMissingFolderIsAnInvalidPath) {
  TempDir dir;
  VtVideoEncoder encoder;
  try {
    encoder.Open({dir.File("missing/a.mp4"), {64, 48}, 30, 1'000'000, false});
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath);
    EXPECT_EQ(e.error().hresult, ENOENT);
  }
}

TEST(VtVideoEncoderErrorsTest, AReadOnlyFolderIsAccessDenied) {
  VtVideoEncoder encoder;
  try {
    encoder.Open({"/System/a.mp4", {64, 48}, 30, 1'000'000, false});
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kFileAccessDenied);
  }
}

TEST(VtVideoEncoderErrorsTest, FinalizeWithoutFramesFails) {
  TempDir dir;
  VtVideoEncoder encoder;
  encoder.Open({dir.File("empty.mp4"), {64, 48}, 30, 1'000'000, false});
  try {
    encoder.Finalize();
    FAIL() << "Finalize() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kFinalizationFailed);
  }
}

TEST(VtVideoEncoderErrorsTest, AnUnfinishedFileIsDiscardedQuietly) {
  TempDir dir;
  auto encoder = std::make_unique<VtVideoEncoder>();
  encoder->Open({dir.File("a.mp4"), {64, 48}, 30, 1'000'000, false});
  const auto frame = MakeNv12Frame(64, 48);
  encoder->WriteFrame(frame.get(), 0, kFrameHns);
  encoder.reset();  // No crash, no hang.
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
