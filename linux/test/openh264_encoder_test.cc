#include "src/openh264_encoder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <random>

#include "src/gst_frame_converter.h"
#include "src/media_time.h"
#include "test/audio_test_utils.h"
#include "test/temp_dir.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr VideoSize kSize{320, 240};
constexpr uint32_t kFps = 30;

int64_t Hns(int64_t frame) { return frame * kHnsPerSecond / kFps; }

GstBufferPtr Solid(Rgb color, VideoSize size = kSize) {
  GstFrameConverter converter(size);
  const TestFrame frame(size.width, size.height, color);
  const CapturedFrame captured = frame.frame();
  return GstBufferPtr(gst_buffer_ref(converter.Process(
      {GstBufferPtr(gst_buffer_ref(captured.buffer)), captured.info, captured.content, 1})));
}

// Like a TV without a signal. (OpenH264 fails on small frames of random
// colors, which no screen shows.)
GstBufferPtr Noise(VideoSize size, uint32_t seed, uint32_t contrast = 256) {
  const GstVideoInfo info = EncoderInputInfo(size, kFps);
  GstBufferPtr buffer(gst_buffer_new_allocate(nullptr, GST_VIDEO_INFO_SIZE(&info), nullptr));
  GstMapInfo map;
  gst_buffer_map(buffer.get(), &map, GST_MAP_WRITE);
  std::fill_n(map.data, map.size, uint8_t{128});
  std::minstd_rand random(seed);
  std::generate_n(map.data, size_t{size.width} * size.height, [&] { return static_cast<uint8_t>(128 - contrast / 2 + (random() >> 8) % contrast); });
  gst_buffer_unmap(buffer.get(), &map);
  return buffer;
}

RecorderError OpenError(const VideoEncoderConfig& config) {
  try {
    OpenH264Encoder().Open(config);
  } catch (const RecorderErrorException& e) {
    return e.error();
  }
  ADD_FAILURE() << "Open() should have thrown";
  return {};
}

}  // namespace

TEST(OpenH264EncoderTest, WritesAnMp4WithTheGivenFrames) {
  const TempDir dir;
  const std::string path = dir.File("a.mp4");
  const Rgb red{200, 30, 40};
  const Rgb blue{20, 60, 220};
  const GstBufferPtr first = Solid(red);
  const GstBufferPtr second = Solid(blue);
  OpenH264Encoder encoder;
  encoder.Open({path, kSize, kFps, 2'000'000});
  for (int i = 0; i < 60; ++i) {
    encoder.WriteFrame(i < 30 ? first.get() : second.get(), Hns(i), Hns(i + 1) - Hns(i));
  }
  encoder.Finalize();
  EXPECT_FALSE(encoder.info().hardware);
  EXPECT_EQ(encoder.info().name, "openh264enc");

  const DecodedVideo video = DecodeMp4(path);
  EXPECT_EQ(video.codec, "video/x-h264");
  EXPECT_EQ(video.width, kSize.width);
  EXPECT_EQ(video.height, kSize.height);
  ASSERT_EQ(video.frames.size(), 60u);
  EXPECT_NEAR(video.seconds, 2.0, 0.01);
  for (size_t i = 0; i < video.frames.size(); ++i) {
    EXPECT_NEAR(video.frames[i].seconds, static_cast<double>(i) / kFps, 0.001);
  }
  // Exactly at frame 30, not one later.
  EXPECT_TRUE(Near(video.frames[29].picture.At(160, 120), red, 6));
  EXPECT_TRUE(Near(video.frames[30].picture.At(160, 120), blue, 6));
}

TEST(OpenH264EncoderTest, KeepsGapsInTheTimeline) {
  const TempDir dir;
  const GstBufferPtr frame = Solid({90, 90, 90});
  OpenH264Encoder encoder;
  encoder.Open({dir.File("a.mp4"), kSize, kFps, 2'000'000});
  for (const int i : {0, 1, 5, 6}) encoder.WriteFrame(frame.get(), Hns(i), Hns(i + 1) - Hns(i));
  encoder.Finalize();
  const DecodedVideo video = DecodeMp4(dir.File("a.mp4"));
  ASSERT_EQ(video.frames.size(), 4u);
  EXPECT_NEAR(video.frames[2].seconds, 5.0 / kFps, 0.001);
  EXPECT_NEAR(video.seconds, 7.0 / kFps, 0.001);
}

TEST(OpenH264EncoderTest, WritesAnAacTrack) {
  const TempDir dir;
  const GstBufferPtr frame = Solid({90, 90, 90});
  OpenH264Encoder encoder;
  encoder.Open({dir.File("a.mp4"), kSize, kFps, 2'000'000, AudioStreamConfig{48000, 2, 128'000}});
  // The audio comes a second later than the video, which must not wait.
  for (int i = 0; i < 60; ++i) encoder.WriteFrame(frame.get(), Hns(i), Hns(i + 1) - Hns(i));
  const std::vector<float> silence(48000 * 2);
  encoder.WriteAudio(silence.data(), 48000, 0);
  encoder.WriteAudio(Tone(1000, 1).data(), 48000, kHnsPerSecond);
  encoder.Finalize();
  EXPECT_EQ(DecodeMp4(dir.File("a.mp4")).frames.size(), 60u);
  const DecodedAudio audio = DecodeAudio(dir.File("a.mp4"));
  EXPECT_NEAR(audio.FindTone(1000), 1.0, 0.006);
  EXPECT_NEAR(audio.seconds(), 2.0, 0.045);
}

TEST(OpenH264EncoderTest, FollowsTheBitrate) {
  const TempDir dir;
  constexpr VideoSize kNoiseSize{640, 480};
  std::vector<GstBufferPtr> frames;
  for (uint32_t i = 0; i < 6; ++i) frames.push_back(Noise(kNoiseSize, i + 1, 24));
  const auto size_at = [&](uint32_t bitrate) {
    const std::string path = dir.File(std::to_string(bitrate) + ".mp4");
    OpenH264Encoder encoder;
    encoder.Open({path, kNoiseSize, kFps, bitrate});
    for (int i = 0; i < 90; ++i) {
      encoder.WriteFrame(frames[i % frames.size()].get(), Hns(i), Hns(i + 1) - Hns(i));
    }
    encoder.Finalize();
    return static_cast<double>(std::filesystem::file_size(path)) * 8 / 3;  // Bits per second.
  };
  EXPECT_NEAR(size_at(3'000'000), 3'000'000, 600'000);
  EXPECT_NEAR(size_at(9'000'000), 9'000'000, 1'800'000);
}

TEST(OpenH264EncoderTest, ReportsPathsItCannotWrite) {
  const TempDir dir;
  EXPECT_EQ(OpenError({dir.File("missing/a.mp4"), kSize, kFps, 1'000'000}).code,
            ErrorCode::kInvalidOutputPath);
}

TEST(OpenH264EncoderTest, RejectsSizesItCannotEncode) {
  const TempDir dir;
  const RecorderError large = OpenError({dir.File("a.mp4"), {5120, 2880}, kFps, 1'000'000});
  EXPECT_EQ(large.code, ErrorCode::kEncoderUnavailable);
  EXPECT_NE(large.message.find("5120x2880"), std::string::npos);
  EXPECT_EQ(OpenError({dir.File("a.mp4"), {8, 8}, kFps, 1'000'000}).code,
            ErrorCode::kEncoderUnavailable);
  EXPECT_FALSE(std::filesystem::exists(dir.File("a.mp4")));
}

TEST(OpenH264EncoderTest, Encodes4K) {
  const TempDir dir;
  constexpr VideoSize kLarge{3840, 2160};
  const GstBufferPtr frame = Solid({10, 200, 90}, kLarge);
  OpenH264Encoder encoder;
  encoder.Open({dir.File("a.mp4"), kLarge, kFps, 20'000'000});
  for (int i = 0; i < 3; ++i) encoder.WriteFrame(frame.get(), Hns(i), Hns(i + 1) - Hns(i));
  encoder.Finalize();
  EXPECT_EQ(DecodeMp4(dir.File("a.mp4")).frames.size(), 3u);
}

// Every write to /dev/full fails like on a full disk.
TEST(OpenH264EncoderTest, FullDiskFailsInsteadOfHanging) {
  constexpr VideoSize kNoiseSize{640, 480};
  OpenH264Encoder encoder;
  encoder.Open({"/dev/full", kNoiseSize, kFps, 20'000'000});
  std::optional<RecorderError> error;
  for (int i = 0; i < 300 && !error; ++i) {
    try {
      encoder.WriteFrame(Noise(kNoiseSize, i + 1).get(), Hns(i), Hns(i + 1) - Hns(i));
    } catch (const RecorderErrorException& e) {
      error = e.error();
    }
  }
  ASSERT_TRUE(error);
  EXPECT_EQ(error->code, ErrorCode::kRecordingFailed);
  EXPECT_EQ(error->hresult, ENOSPC);
  EXPECT_THROW(encoder.Finalize(), RecorderErrorException);
}

TEST(OpenH264EncoderTest, NamesTheMissingPackage) {
  EnsureGStreamerStarted();
  try {
    MakeGstElement("no_such_element", "some-package", ErrorCode::kEncoderUnavailable);
    FAIL() << "MakeGstElement() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kEncoderUnavailable);
    EXPECT_NE(e.error().message.find("no_such_element"), std::string::npos);
    EXPECT_NE(e.error().message.find("some-package"), std::string::npos);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
