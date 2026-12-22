#include <gtest/gtest.h>

#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

#include "src/audio_file_writer_factory.h"
#include "src/audio_sink_fanout.h"
#include "src/mf_audio_file_writer.h"
#include "src/recorder_error.h"
#include "src/wav_file_writer.h"
#include "test/audio_test_utils.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr AudioStreamConfig kConfig{48000, 2, 128000};

// Writes |seconds| of a constant |value| in 10 ms chunks.
void WriteConstant(IAudioSink* sink, float value, int seconds) {
  const uint32_t frames = 480;
  std::vector<float> samples(frames * 2, value);
  for (int chunk = 0; chunk < seconds * 100; ++chunk) {
    sink->WriteAudio(samples.data(), frames, int64_t{chunk} * 100'000);
  }
}

// A path in a directory that does not exist.
std::wstring MissingDirectoryPath(const wchar_t* name) {
  wchar_t dir[MAX_PATH];
  GetTempPathW(MAX_PATH, dir);
  return std::wstring(dir) + L"dsr_no_such_directory\\" + name;
}

bool FileExists(const std::wstring& path) {
  return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::vector<uint8_t> ReadBytes(const std::wstring& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

uint32_t U32At(const std::vector<uint8_t>& bytes, size_t offset) {
  return bytes[offset] | bytes[offset + 1] << 8 | bytes[offset + 2] << 16 |
         static_cast<uint32_t>(bytes[offset + 3]) << 24;
}

// Records every call, optionally failing.
class RecordingSink : public IAudioSink {
 public:
  explicit RecordingSink(std::vector<int>* calls, int id, bool fail = false)
      : calls_(calls), id_(id), fail_(fail) {}
  void WriteAudio(const float*, uint32_t, int64_t) override {
    calls_->push_back(id_);
    if (fail_) throw RecorderErrorException(ErrorCode::kRecordingFailed, "full disk");
  }

 private:
  std::vector<int>* calls_;
  int id_;
  bool fail_;
};

}  // namespace

TEST(WavFileWriterTest, WritesA16BitPcmFileWithCorrectSizes) {
  TempFile file(L"separate.wav");
  WavFileWriter writer(file.path());
  writer.Open(kConfig);
  WriteConstant(&writer, 0.5f, 1);
  writer.Finalize();

  const std::vector<uint8_t> bytes = ReadBytes(file.path());
  const uint32_t data_bytes = 48000 * 2 * 2;
  ASSERT_EQ(bytes.size(), 44u + data_bytes);
  EXPECT_EQ(std::string(bytes.begin(), bytes.begin() + 4), "RIFF");
  EXPECT_EQ(U32At(bytes, 4), 36u + data_bytes);
  EXPECT_EQ(U32At(bytes, 24), 48000u);
  EXPECT_EQ(U32At(bytes, 40), data_bytes);

  AudioTrack track;
  ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
  EXPECT_EQ(track.subtype, MFAudioFormat_PCM);
  EXPECT_EQ(track.sample_rate, 48000u);
  EXPECT_EQ(track.channels, 2u);
  EXPECT_EQ(track.duration_hns, 10'000'000);
  EXPECT_NEAR(track.samples[track.samples.size() / 2], 0.5f, 0.001f);
}

TEST(WavFileWriterTest, MissingDirectoryIsInvalidOutputPath) {
  const std::wstring path = MissingDirectoryPath(L"audio.wav");
  WavFileWriter writer(path);
  try {
    writer.Open(kConfig);
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath) << e.error().message;
  }
}

TEST(WavFileWriterTest, WritingBeforeOpenFails) {
  TempFile file(L"closed.wav");
  WavFileWriter writer(file.path());
  const float sample[2] = {0, 0};
  EXPECT_THROW(writer.WriteAudio(sample, 1, 0), RecorderErrorException);
  EXPECT_THROW(writer.Finalize(), RecorderErrorException);
}

TEST(MfAudioFileWriterTest, WritesAnAacM4aFile) {
  TempFile file(L"separate.m4a");
  MfAudioFileWriter writer(file.path());
  writer.Open(kConfig);
  WriteConstant(&writer, 0.5f, 2);
  writer.Finalize();

  AudioTrack track;
  ASSERT_TRUE(ReadAudioTrack(file.path(), &track));
  EXPECT_EQ(track.subtype, MFAudioFormat_AAC);
  EXPECT_EQ(track.sample_rate, 48000u);
  EXPECT_EQ(track.channels, 2u);
  EXPECT_NEAR(track.duration_hns / 1e7, 2.0, 0.1);  // AAC priming and padding.
  EXPECT_NEAR(track.samples[track.samples.size() / 2], 0.5f, 0.05f);
}

TEST(MfAudioFileWriterTest, MissingDirectoryFailsWithoutAFile) {
  const std::wstring path = MissingDirectoryPath(L"audio.m4a");
  MfAudioFileWriter writer(path);
  try {
    writer.Open(kConfig);
    FAIL() << "Open() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_NE(e.error().code, ErrorCode::kRecordingFailed) << e.error().message;
  }
  EXPECT_FALSE(FileExists(path));
}

TEST(AudioFileWriterFactoryTest, PicksTheWriterByExtension) {
  EXPECT_NE(dynamic_cast<MfAudioFileWriter*>(CreateAudioFileWriter(L"C:\\a\\b.m4a").get()),
            nullptr);
  EXPECT_NE(dynamic_cast<MfAudioFileWriter*>(CreateAudioFileWriter(L"C:\\a\\b.M4A").get()),
            nullptr);
  EXPECT_NE(dynamic_cast<WavFileWriter*>(CreateAudioFileWriter(L"C:\\a\\b.Wav").get()), nullptr);
  for (const wchar_t* path : {L"C:\\a\\b.mp3", L"C:\\a\\b", L".wav", L"C:\\a\\b.wav.txt"}) {
    try {
      CreateAudioFileWriter(path);
      ADD_FAILURE() << "should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath);
    }
  }
}

TEST(AudioSinkFanoutTest, WritesToEverySinkInOrder) {
  std::vector<int> calls;
  RecordingSink first(&calls, 1), second(&calls, 2);
  AudioSinkFanout fanout({&first, &second});
  const float sample[2] = {0, 0};
  fanout.WriteAudio(sample, 1, 0);
  fanout.WriteAudio(sample, 1, 0);
  EXPECT_EQ(calls, (std::vector<int>{1, 2, 1, 2}));
}

TEST(AudioSinkFanoutTest, ThrowsTheFirstFailure) {
  std::vector<int> calls;
  RecordingSink failing(&calls, 1, true), other(&calls, 2);
  AudioSinkFanout fanout({&failing, &other});
  const float sample[2] = {0, 0};
  EXPECT_THROW(fanout.WriteAudio(sample, 1, 0), RecorderErrorException);
  EXPECT_EQ(calls, (std::vector<int>{1}));
}

}  // namespace test
}  // namespace desktop_screen_recorder
