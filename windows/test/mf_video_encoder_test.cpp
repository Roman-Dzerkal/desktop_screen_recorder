#include <gtest/gtest.h>

#include "src/d3d11_device.h"
#include "src/mf_video_encoder.h"
#include "src/recorder_error.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr int64_t kHnsPerSecond = 10'000'000;

// Writes |frames| frames of a solid texture at |fps| and finalizes.
VideoSize EncodeSolidVideo(const std::wstring& path, uint32_t width,
                           uint32_t height, uint32_t fps, int frames) {
  auto device = CreateD3D11Device();
  auto texture = CreateSolidTexture(device.get(), width, height, 0xFF3366CC);
  MfVideoEncoder encoder(device);
  const VideoSize size = encoder.Open({path, width, height, fps});
  for (int i = 0; i < frames; ++i) {
    const int64_t start = i * kHnsPerSecond / fps;
    const int64_t end = (i + 1) * kHnsPerSecond / fps;
    encoder.WriteFrame(texture.get(), start, end - start);
  }
  encoder.Finalize();
  return size;
}

}  // namespace

TEST(MfVideoEncoderTest, WritesPlayableH264Mp4) {
  TempFile file(L"encoder.mp4");
  const VideoSize size = EncodeSolidVideo(file.path(), 640, 360, 30, 30);
  EXPECT_EQ(size.width, 640u);
  EXPECT_EQ(size.height, 360u);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
  EXPECT_EQ(info.width, 640u);
  EXPECT_EQ(info.height, 360u);
  EXPECT_EQ(info.frames, 30);
  EXPECT_NEAR(static_cast<double>(info.duration_hns) / kHnsPerSecond, 1.0, 0.05);
}

TEST(MfVideoEncoderTest, RoundsOddSizeDownToEven) {
  TempFile file(L"odd.mp4");
  const VideoSize size = EncodeSolidVideo(file.path(), 641, 361, 24, 5);
  EXPECT_EQ(size.width, 640u);
  EXPECT_EQ(size.height, 360u);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.width, 640u);
  EXPECT_EQ(info.height, 360u);
}

TEST(MfVideoEncoderTest, MissingDirectoryIsInvalidOutputPath) {
  TempFile dir(L"no_such_dir");
  MfVideoEncoder encoder(CreateD3D11Device());
  try {
    encoder.Open({dir.path() + L"\\video.mp4", 640, 360, 30});
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath) << e.what();
    EXPECT_TRUE(e.error().hresult.has_value());
  }
}

TEST(MfVideoEncoderTest, FinalizeWithoutOpenFails) {
  MfVideoEncoder encoder(CreateD3D11Device());
  try {
    encoder.Finalize();
    FAIL() << "Finalize() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kFinalizationFailed);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
