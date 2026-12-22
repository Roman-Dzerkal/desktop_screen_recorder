#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <vector>

#include "src/d3d11_device.h"
#include "src/mf_video_encoder.h"
#include "src/recorder_error.h"
#include "src/video_processor_scaler.h"
#include "test/audio_test_utils.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr int64_t kHnsPerSecond = 10'000'000;
constexpr uint32_t kTestBitrate = 2'000'000;

// Writes |frames| frames of a solid texture at |fps| and finalizes.
VideoSize EncodeSolidVideo(const std::wstring& path, uint32_t width,
                           uint32_t height, uint32_t fps, int frames) {
  auto device = CreateD3D11Device();
  auto texture = CreateSolidTexture(device.get(), width, height, 0xFF3366CC);
  MfVideoEncoder encoder(device);
  const VideoSize size = encoder.Open({path, width, height, fps, kTestBitrate});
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
    encoder.Open({dir.path() + L"\\video.mp4", 640, 360, 30, kTestBitrate});
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath) << e.what();
    EXPECT_TRUE(e.error().hresult.has_value());
  }
}

TEST(MfVideoEncoderTest, SoftwareOnlyNeverUsesHardware) {
  TempFile file(L"software.mp4");
  auto device = CreateD3D11Device();
  auto texture = CreateSolidTexture(device.get(), 640, 360, 0xFF3366CC);
  MfVideoEncoder encoder(device, /*allow_hardware=*/false);
  encoder.Open({file.path(), 640, 360, 30, kTestBitrate});
  EXPECT_FALSE(encoder.is_hardware());
  // Media Foundation cannot finalize a file without samples.
  encoder.WriteFrame(texture.get(), 0, kHnsPerSecond / 30);
  encoder.Finalize();
}

// Uses the GPU's H.264 encoder if there is one; otherwise checks the
// software fallback.
TEST(MfVideoEncoderTest, HardwareAllowedWritesPlayableMp4) {
  TempFile file(L"hardware.mp4");
  auto device = CreateD3D11Device();
  auto texture = CreateSolidTexture(device.get(), 1280, 720, 0xFF3366CC);
  MfVideoEncoder encoder(device, /*allow_hardware=*/true);
  encoder.Open({file.path(), 1280, 720, 30, kTestBitrate});
  std::printf("  hardware encoder: %s\n", encoder.is_hardware() ? "yes" : "no (software)");
  for (int i = 0; i < 30; ++i) {
    encoder.WriteFrame(texture.get(), i * kHnsPerSecond / 30, kHnsPerSecond / 30);
  }
  encoder.Finalize();

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
  EXPECT_EQ(info.width, 1280u);
  EXPECT_EQ(info.frames, 30);
}


namespace {

// Encodes 10 frames of a solid |color| (ARGB) given to the encoder as
// |format| (NV12 converted by the GPU scaler, or BGRA), decodes the file and
// returns the center pixel of the middle frame.
uint32_t RoundTrip(uint32_t color, PixelFormat format, bool allow_hardware) {
  TempFile file(L"color.mp4");
  auto device = CreateD3D11Device();
  auto bgra = CreateSolidTexture(device.get(), 256, 144, color);
  VideoProcessorScaler scaler(device, {256, 144}, std::nullopt, format);
  MfVideoEncoder encoder(device, allow_hardware);
  VideoEncoderConfig config{file.path(), 256, 144, 30, kTestBitrate};
  config.format = format;
  encoder.Open(config);
  for (int i = 0; i < 10; ++i) {
    encoder.WriteFrame(scaler.Process(bgra.get(), {256, 144}), i * kHnsPerSecond / 30,
                       kHnsPerSecond / 30);
  }
  encoder.Finalize();
  const std::vector<VideoFrameSample> frames = ReadCenterRed(file.path());
  return frames.empty() ? 0 : frames[frames.size() / 2].center_argb;
}

int WorstChannelError(uint32_t actual, uint32_t expected) {
  int worst = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    worst = std::max(worst, std::abs(int((actual >> shift) & 0xFF) - int((expected >> shift) & 0xFF)));
  }
  return worst;
}

}  // namespace

class EncoderColorTest : public ::testing::TestWithParam<bool> {};

// NV12 frames converted on the GPU keep their colors through the encoder and
// a decoder, as BGRA frames converted by the Sink Writer do. Prints both.
TEST_P(EncoderColorTest, Nv12FramesKeepTheirColors) {
  const bool hardware = GetParam();
  const uint32_t colors[] = {0xFF3366CC, 0xFFC08040, 0xFFFF0000, 0xFF00FF00,
                             0xFF0000FF, 0xFFFFFFFF, 0xFF808080, 0xFF101010};
  for (uint32_t color : colors) {
    SCOPED_TRACE(::testing::Message() << std::hex << color);
    const uint32_t nv12 = RoundTrip(color, PixelFormat::kNv12, hardware);
    const uint32_t bgra = RoundTrip(color, PixelFormat::kBgra, hardware);
    std::printf("  %s %08X: NV12 %08X (error %d), BGRA %08X (error %d)\n",
                hardware ? "hw" : "sw", color, nv12, WorstChannelError(nv12, color), bgra,
                WorstChannelError(bgra, color));
    EXPECT_LE(WorstChannelError(nv12, color), 6) << std::hex << nv12;
  }
}

INSTANTIATE_TEST_SUITE_P(SoftwareAndHardware, EncoderColorTest, ::testing::Values(false, true),
                         [](const auto& info) { return info.param ? "Hardware" : "Software"; });

TEST(MfVideoEncoderTest, Nv12StreamIsMarkedBt709StudioRange) {
  TempFile file(L"nv12_marked.mp4");
  auto device = CreateD3D11Device();
  auto bgra = CreateSolidTexture(device.get(), 256, 144, 0xFF3366CC);
  VideoProcessorScaler scaler(device, {256, 144}, std::nullopt, PixelFormat::kNv12);
  MfVideoEncoder encoder(device, /*allow_hardware=*/false);
  VideoEncoderConfig config{file.path(), 256, 144, 30, kTestBitrate};
  config.format = PixelFormat::kNv12;
  encoder.Open(config);
  encoder.WriteFrame(scaler.Process(bgra.get(), {256, 144}), 0, kHnsPerSecond / 30);
  encoder.Finalize();

  ASSERT_TRUE(SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)));
  {
    winrt::com_ptr<IMFSourceReader> reader;
    ASSERT_TRUE(SUCCEEDED(MFCreateSourceReaderFromURL(file.path().c_str(), nullptr, reader.put())));
    winrt::com_ptr<IMFMediaType> type;
    ASSERT_TRUE(SUCCEEDED(reader->GetNativeMediaType(
        static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, type.put())));
    EXPECT_EQ(MFGetAttributeUINT32(type.get(), MF_MT_YUV_MATRIX, 0),
              UINT32{MFVideoTransferMatrix_BT709});
    EXPECT_EQ(MFGetAttributeUINT32(type.get(), MF_MT_VIDEO_NOMINAL_RANGE, 0),
              UINT32{MFNominalRange_16_235});
  }
  MFShutdown();
}

TEST(MfVideoEncoderTest, ZeroBitrateIsRejected) {
  TempFile file(L"zero_bitrate.mp4");
  MfVideoEncoder encoder(CreateD3D11Device());
  try {
    encoder.Open({file.path(), 640, 360, 30, 0});
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kEncoderUnavailable);
  }
}

namespace {

// Encodes |seconds| of 640x360 gray with faint random noise that changes
// every frame. Coarse quantization can drop the noise and fine quantization keeps
// it, so the file size follows the target bitrate. (Full-range noise does not
// work: it needs ~9 Mbit/s even at the coarsest quantizer.) Returns the file
// size in bytes.
uint64_t EncodeNoise(const std::wstring& path, uint32_t bitrate, uint32_t seconds) {
  constexpr uint32_t kWidth = 640, kHeight = 360, kFps = 30;
  const uint32_t frames = kFps * seconds;
  auto device = CreateD3D11Device();
  MfVideoEncoder encoder(device, /*allow_hardware=*/false);
  encoder.Open({path, kWidth, kHeight, kFps, bitrate});

  uint32_t state = 12345;  // Deterministic xorshift noise.
  std::vector<uint32_t> pixels(kWidth * kHeight);
  for (uint32_t i = 0; i < frames; ++i) {
    for (uint32_t& pixel : pixels) {
      state ^= state << 13;
      state ^= state >> 17;
      state ^= state << 5;
      const uint32_t gray = 124 + (state & 7);  // 124..131
      pixel = 0xFF000000 | gray << 16 | gray << 8 | gray;
    }
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = kWidth;
    desc.Height = kHeight;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    const D3D11_SUBRESOURCE_DATA data = {pixels.data(), kWidth * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(device->CreateTexture2D(&desc, &data, texture.put()));
    const int64_t start = i * kHnsPerSecond / kFps;
    const int64_t end = (i + 1) * kHnsPerSecond / kFps;
    encoder.WriteFrame(texture.get(), start, end - start);
  }
  encoder.Finalize();

  WIN32_FILE_ATTRIBUTE_DATA attributes = {};
  GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes);
  return (static_cast<uint64_t>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
}

}  // namespace

TEST(MfVideoEncoderTest, FileSizeFollowsTheBitrate) {
  // The rate control averages over a window of a few seconds and the first
  // key frame is expensive, so short clips overshoot low targets (~2x for
  // 2 s); over 8 s the measured rate is within ~15% of the target.
  constexpr uint32_t kSeconds = 8;
  TempFile low_file(L"bitrate_low.mp4");
  TempFile high_file(L"bitrate_high.mp4");
  const double low_rate = EncodeNoise(low_file.path(), 1'000'000, kSeconds) * 8.0 / kSeconds;
  const double high_rate = EncodeNoise(high_file.path(), 4'000'000, kSeconds) * 8.0 / kSeconds;
  std::printf("  1 Mbit/s target: %.2f Mbit/s, 4 Mbit/s target: %.2f Mbit/s\n",
              low_rate / 1e6, high_rate / 1e6);

  EXPECT_GT(high_rate, low_rate * 2.5);
  EXPECT_NEAR(low_rate, 1'000'000, 400'000);
  EXPECT_NEAR(high_rate, 4'000'000, 1'200'000);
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
