#ifndef DESKTOP_SCREEN_RECORDER_WAV_FILE_WRITER_H_
#define DESKTOP_SCREEN_RECORDER_WAV_FILE_WRITER_H_

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "audio_file_writer.h"

namespace desktop_screen_recorder {

// Writes a WAV file with 16-bit PCM. The samples are written as they come
// (the track is gapless, so timestamps are not needed); the header sizes are
// filled in by Finalize(). A WAV file holds at most 4 GB (about 6 hours of
// 48 kHz stereo): writing past that fails with kRecordingFailed.
class WavFileWriter final : public IAudioFileWriter {
 public:
  explicit WavFileWriter(std::wstring path);
  ~WavFileWriter() override;  // Leaves an unfinalized file incomplete.

  WavFileWriter(const WavFileWriter&) = delete;
  WavFileWriter& operator=(const WavFileWriter&) = delete;

  void Open(const AudioStreamConfig& config) override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;
  void Finalize() override;

 private:
  void Close();

  std::wstring path_;
  AudioStreamConfig config_{};
  HANDLE file_ = INVALID_HANDLE_VALUE;
  uint64_t data_bytes_ = 0;
  std::vector<int16_t> buffer_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WAV_FILE_WRITER_H_
