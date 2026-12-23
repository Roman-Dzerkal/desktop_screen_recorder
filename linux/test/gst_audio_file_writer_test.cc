#include "src/gst_audio_file_writer.h"

#include <gtest/gtest.h>

#include <cerrno>
#include <filesystem>

#include "test/audio_test_utils.h"
#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr AudioStreamConfig kStereo{48000, 2, 128'000};

// Writes |samples| in packets of 10 ms.
void Write(IAudioSink& sink, const std::vector<float>& samples) {
  for (size_t at = 0; at < samples.size(); at += 960) {
    sink.WriteAudio(samples.data() + at,
                    static_cast<uint32_t>(std::min<size_t>(960, samples.size() - at) / 2), 0);
  }
}

// 1 s of silence, then a tone up to the end at 1.5 s.
std::vector<float> SilenceThenTone() {
  std::vector<float> samples(48000 * 2);
  const std::vector<float> tone = Tone(1000, 0.5);
  samples.insert(samples.end(), tone.begin(), tone.end());
  return samples;
}

}  // namespace

TEST(GstAudioFileWriterTest, KeepsEverySoundInItsPlace) {
  const TempDir dir;
  for (const char* name : {"a.m4a", "a.WAV"}) {
    const std::string path = dir.File(name);
    const auto writer = CreateAudioFileWriter(path);
    writer->Open(kStereo);
    Write(*writer, SilenceThenTone());
    writer->Finalize();
    if (std::string(name) == "a.WAV") {
      EXPECT_EQ(std::filesystem::file_size(path), 44 + 72'000 * 4);
      std::filesystem::rename(path, dir.File("a.wav"));
    }
    const DecodedAudio audio = DecodeAudio(dir.File(name == std::string("a.WAV") ? "a.wav" : name));
    EXPECT_EQ(audio.sample_rate, 48000u);
    EXPECT_EQ(audio.channels, 2u);
    EXPECT_NEAR(audio.FindTone(1000), 1.0, 0.006) << name;
    EXPECT_NEAR(audio.seconds(), 1.5, 0.045) << name;
    EXPECT_GE(audio.seconds(), 1.5) << name;
    // Up to the very end.
    float peak = 0;
    for (double time = 1.49; time < 1.499; time += 1.0 / 48000) {
      peak = std::max(peak, audio.At(time));
    }
    EXPECT_NEAR(peak, 0.5, 0.1) << name;
  }
}

TEST(GstAudioFileWriterTest, WritesTracksOfAnyLength) {
  const TempDir dir;
  for (const char* name : {"a.m4a", "a.wav"}) {
    const auto writer = CreateAudioFileWriter(dir.File(name));
    writer->Open(kStereo);
    Write(*writer, std::vector<float>(480 * 2));  // Shorter than the encoder delay.
    writer->Finalize();
    EXPECT_GE(DecodeAudio(dir.File(name)).seconds(), 0.01);
  }
}

TEST(GstAudioFileWriterTest, ReportsErrors) {
  const TempDir dir;
  const auto open_error = [](const std::string& path) {
    try {
      CreateAudioFileWriter(path)->Open(kStereo);
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  };
  EXPECT_EQ(open_error(dir.File("a.mp3")), ErrorCode::kInvalidOutputPath);
  EXPECT_EQ(open_error(dir.File("wav")), ErrorCode::kInvalidOutputPath);
  EXPECT_EQ(open_error(dir.File("missing/a.wav")), ErrorCode::kInvalidOutputPath);

  GstAudioFileWriter full("/dev/full", GstAudioFileWriter::Format::kWav);
  full.Open(kStereo);
  std::optional<RecorderError> error;
  try {
    Write(full, SilenceThenTone());
    full.Finalize();
  } catch (const RecorderErrorException& e) {
    error = e.error();
  }
  ASSERT_TRUE(error);
  EXPECT_EQ(error->hresult, ENOSPC);
}

}  // namespace test
}  // namespace desktop_screen_recorder
