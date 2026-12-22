// Runs the GPU's hardware H.264 encoder. Tests are skipped on machines
// without one that takes D3D11 NV12 textures.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <vector>

#include "src/d3d11_device.h"
#include "src/mf_gpu_video_encoder.h"
#include "src/recorder_error.h"
#include "src/video_processor_scaler.h"
#include "test/audio_test_utils.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr int64_t kHnsPerSecond = 10'000'000;
constexpr uint32_t kBitrate = 4'000'000;

class MfGpuVideoEncoderTest : public ::testing::Test {
 protected:
  void SetUp() override { device_ = CreateD3D11Device(); }

  // A config for NV12 frames of |width| x |height| at 30 fps.
  static VideoEncoderConfig Config(const std::wstring& path, uint32_t width, uint32_t height) {
    VideoEncoderConfig config{path, width, height, 30, kBitrate};
    config.format = PixelFormat::kNv12;
    return config;
  }

  // Opens |encoder|, or skips the test if this GPU has no usable encoder.
  bool OpenOrSkip(MfGpuVideoEncoder& encoder, const VideoEncoderConfig& config) {
    try {
      encoder.Open(config);
      return true;
    } catch (const RecorderErrorException& e) {
      if (e.error().code != ErrorCode::kEncoderUnavailable) throw;
      std::printf("  no hardware encoder: %s\n", e.what());
      return false;
    }
  }

  // Encodes |frames| frames of a solid |color| (ARGB) converted to NV12 on
  // the GPU. Returns false if skipped.
  bool Encode(const std::wstring& path, uint32_t width, uint32_t height, uint32_t color,
              int frames, EncoderInfo* info = nullptr) {
    auto bgra = CreateSolidTexture(device_.get(), width, height, color);
    VideoProcessorScaler scaler(device_, {width, height}, std::nullopt, PixelFormat::kNv12);
    MfGpuVideoEncoder encoder(device_);
    if (!OpenOrSkip(encoder, Config(path, width, height))) return false;
    for (int i = 0; i < frames; ++i) {
      const int64_t start = i * kHnsPerSecond / 30;
      const int64_t end = (i + 1) * kHnsPerSecond / 30;
      encoder.WriteFrame(scaler.Process(bgra.get(), {width, height}), start, end - start);
    }
    encoder.Finalize();
    if (info) *info = encoder.info();
    return true;
  }

  winrt::com_ptr<ID3D11Device> device_;
};

int WorstChannelError(uint32_t actual, uint32_t expected) {
  int worst = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    worst = std::max(worst,
                     std::abs(int((actual >> shift) & 0xFF) - int((expected >> shift) & 0xFF)));
  }
  return worst;
}

DWORD HandleCount() {
  DWORD count = 0;
  GetProcessHandleCount(GetCurrentProcess(), &count);
  return count;
}

}  // namespace

TEST_F(MfGpuVideoEncoderTest, WritesPlayableH264Mp4) {
  TempFile file(L"gpu.mp4");
  EncoderInfo info;
  if (!Encode(file.path(), 1280, 720, 0xFF3366CC, 60, &info)) GTEST_SKIP();
  std::printf("  encoder: %ls\n", info.name.c_str());
  EXPECT_TRUE(info.hardware);
  EXPECT_FALSE(info.name.empty());

  Mp4Info mp4;
  ASSERT_TRUE(InspectMp4(file.path(), &mp4));
  EXPECT_EQ(mp4.subtype, MFVideoFormat_H264);
  EXPECT_EQ(mp4.width, 1280u);
  EXPECT_EQ(mp4.height, 720u);
  EXPECT_EQ(mp4.frames, 60);
  EXPECT_NEAR(static_cast<double>(mp4.duration_hns) / kHnsPerSecond, 2.0, 0.05);
}

TEST_F(MfGpuVideoEncoderTest, KeepsColors) {
  for (uint32_t color : {0xFF3366CCu, 0xFFC08040u, 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu,
                         0xFFFFFFFFu, 0xFF808080u, 0xFF101010u}) {
    SCOPED_TRACE(::testing::Message() << std::hex << color);
    TempFile file(L"gpu_color.mp4");
    if (!Encode(file.path(), 256, 144, color, 10)) GTEST_SKIP();
    const std::vector<VideoFrameSample> frames = ReadCenterRed(file.path());
    ASSERT_EQ(frames.size(), 10u);
    const uint32_t decoded = frames[frames.size() / 2].center_argb;
    EXPECT_LE(WorstChannelError(decoded, color), 6) << std::hex << decoded;
  }
}

TEST_F(MfGpuVideoEncoderTest, WritesAnAudioTrack) {
  TempFile file(L"gpu_audio.mp4");
  auto bgra = CreateSolidTexture(device_.get(), 640, 360, 0xFF3366CC);
  VideoProcessorScaler scaler(device_, {640, 360}, std::nullopt, PixelFormat::kNv12);
  MfGpuVideoEncoder encoder(device_);
  VideoEncoderConfig config = Config(file.path(), 640, 360);
  config.audio = AudioStreamConfig{48000, 2, 128000};
  if (!OpenOrSkip(encoder, config)) GTEST_SKIP();
  // 1 s of video and of a quiet tone, 10 ms audio packets.
  std::vector<float> packet(480 * 2);
  for (size_t i = 0; i < packet.size(); ++i) packet[i] = 0.1f * ((i / 2) % 48 < 24 ? 1 : -1);
  for (int i = 0; i < 100; ++i) encoder.WriteAudio(packet.data(), 480, i * 100'000);
  for (int i = 0; i < 30; ++i) {
    encoder.WriteFrame(scaler.Process(bgra.get(), {640, 360}), i * kHnsPerSecond / 30,
                       kHnsPerSecond / 30);
  }
  encoder.Finalize();

  AudioTrack track;
  ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
  EXPECT_EQ(track.subtype, MFAudioFormat_AAC);
  EXPECT_EQ(track.sample_rate, 48000u);
  EXPECT_NEAR(static_cast<double>(track.duration_hns) / kHnsPerSecond, 1.0, 0.1);
  Mp4Info mp4;
  ASSERT_TRUE(InspectMp4(file.path(), &mp4));
  EXPECT_EQ(mp4.frames, 30);
}

TEST_F(MfGpuVideoEncoderTest, BgraFramesAreEncoderUnavailable) {
  TempFile file(L"gpu_bgra.mp4");
  MfGpuVideoEncoder encoder(device_);
  VideoEncoderConfig config = Config(file.path(), 640, 360);
  config.format = PixelFormat::kBgra;
  try {
    encoder.Open(config);
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kEncoderUnavailable);
  }
}

TEST_F(MfGpuVideoEncoderTest, MissingDirectoryIsInvalidOutputPath) {
  TempFile dir(L"gpu_no_such_dir");
  MfGpuVideoEncoder encoder(device_);
  try {
    encoder.Open(Config(dir.path() + L"\\video.mp4", 640, 360));
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    if (e.error().code == ErrorCode::kEncoderUnavailable) GTEST_SKIP() << e.what();
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath) << e.what();
  }
}

// The reason for driving the MFT ourselves: through the Sink Writer the
// NVIDIA encoder leaked ~8 OS handles per recording.
TEST_F(MfGpuVideoEncoderTest, DoesNotLeakHandles) {
  TempFile file(L"gpu_leak.mp4");
  for (int i = 0; i < 5; ++i) {
    if (!Encode(file.path(), 640, 360, 0xFF3366CC, 10)) GTEST_SKIP();
  }
  const DWORD before = HandleCount();
  constexpr int kRecordings = 30;
  for (int i = 0; i < kRecordings; ++i) Encode(file.path(), 640, 360, 0xFF3366CC, 10);
  const long growth = static_cast<long>(HandleCount()) - static_cast<long>(before);
  std::printf("  %+ld handles over %d recordings\n", growth, kRecordings);
  EXPECT_LT(growth, kRecordings / 2);  // Under 0.5 a recording.
}

}  // namespace test
}  // namespace desktop_screen_recorder
