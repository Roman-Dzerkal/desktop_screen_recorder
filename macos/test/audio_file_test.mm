#include "src/av_audio_file_writer.h"

#include <gtest/gtest.h>

#include <string>

#include "src/media_time.h"
#include "src/vt_video_encoder.h"
#include "test/audio_test_utils.h"
#include "test/fake_capture.h"
#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

constexpr AudioStreamConfig kStereo{48000, 2, 128'000};

ErrorCode ErrorOf(const std::function<void()>& call) {
  try {
    call();
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
  return ErrorCode::kRecordingFailed;
}

// Writes |seconds| of a 1 kHz tone in packets of 10 ms.
void WriteTone(IAudioSink& sink, double seconds) {
  const uint32_t packet = 480;
  for (uint32_t frame = 0; frame < seconds * 48000; frame += packet) {
    const auto samples = Tone(1000, packet, 0.5f, frame);
    sink.WriteAudio(samples.data(), packet, frame * kHnsPerSecond / 48000);
  }
}

class AudioFileTest : public ::testing::TestWithParam<const char*> {};

TEST_P(AudioFileTest, WritesTheTrack) {
  TempDir dir;
  const std::string path = dir.File(std::string("Звук é.") + GetParam());
  {
    auto writer = CreateAudioFileWriter(path);
    writer->Open(kStereo);
    WriteTone(*writer, 2.0);
    writer->Finalize();
  }
  const AudioFileInfo file = ReadAudioFile(path);
  ASSERT_TRUE(file.readable);
  const bool wav = std::string(GetParam()) == "wav";
  EXPECT_EQ(file.codec, wav ? "lpcm" : "aac ");
  if (wav) EXPECT_EQ(file.bits, 16);
  EXPECT_EQ(file.sample_rate, 48000);
  EXPECT_EQ(file.channels, 2);
  EXPECT_NEAR(file.Seconds(), 2.0, 0.03);
  // The tone survives AAC.
  EXPECT_NEAR(ToneAmplitude(file.samples, 1000, 24000, 48000), 0.5, 0.05);
  EXPECT_LT(ToneAmplitude(file.samples, 3000, 24000, 48000), 0.02);
}

INSTANTIATE_TEST_SUITE_P(Formats, AudioFileTest, ::testing::Values("m4a", "wav"));

TEST(AudioFileWriterTest, RejectsOtherExtensionsAndBadFolders) {
  TempDir dir;
  EXPECT_EQ(ErrorOf([&] { CreateAudioFileWriter(dir.File("a.mp3")); }),
            ErrorCode::kInvalidOutputPath);
  EXPECT_EQ(ErrorOf([&] {
              CreateAudioFileWriter(dir.File("missing/a.m4a"))->Open(kStereo);
            }),
            ErrorCode::kInvalidOutputPath);
  EXPECT_NO_THROW(CreateAudioFileWriter(dir.File("UPPER.WAV")));
}

// The video and its audio track, with either encoder.
class VtAudioTrackTest : public ::testing::TestWithParam<bool> {};

TEST_P(VtAudioTrackTest, WritesAnAacTrackNextToTheVideo) {
  TempDir dir;
  const std::string path = dir.File("with audio.mp4");
  {
    VtVideoEncoder encoder;
    encoder.Open({path, {320, 240}, 30, 2'000'000, GetParam(), kStereo});
    const auto frame = MakeNv12Frame(320, 240, 81, 90, 240);
    const int64_t frame_hns = kHnsPerSecond / 30;
    for (int i = 0; i < 60; ++i) encoder.WriteFrame(frame.get(), i * frame_hns, frame_hns);
    WriteTone(encoder, 2.0);
    encoder.Finalize();
  }
  const VideoFileInfo video = ReadVideoFile(path);
  EXPECT_EQ(video.frames, 60);
  const AudioFileInfo audio = ReadAudioFile(path);
  ASSERT_TRUE(audio.readable);
  EXPECT_EQ(audio.codec, "aac ");
  EXPECT_EQ(audio.channels, 2);
  EXPECT_NEAR(audio.Seconds(), 2.0, 0.03);
  EXPECT_NEAR(ToneAmplitude(audio.samples, 1000, 24000, 48000), 0.5, 0.05);
}

TEST(VtAudioTrackTest, AVideoWithoutAudioHasNoTrack) {
  TempDir dir;
  const std::string path = dir.File("silent.mp4");
  VtVideoEncoder encoder;
  encoder.Open({path, {320, 240}, 30, 2'000'000, true});
  const auto frame = MakeNv12Frame(320, 240, 81, 90, 240);
  encoder.WriteFrame(frame.get(), 0, kHnsPerSecond / 30);
  const float sample[2] = {0, 0};
  EXPECT_EQ(ErrorOf([&] { encoder.WriteAudio(sample, 1, 0); }), ErrorCode::kRecordingFailed);
  encoder.Finalize();
  EXPECT_FALSE(ReadAudioFile(path).readable);
}

INSTANTIATE_TEST_SUITE_P(Encoders, VtAudioTrackTest, ::testing::Values(false, true),
                         [](const auto& info) { return info.param ? "Hardware" : "Software"; });

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
