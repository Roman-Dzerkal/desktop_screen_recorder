#ifndef DESKTOP_SCREEN_RECORDER_MF_AUDIO_FILE_WRITER_H_
#define DESKTOP_SCREEN_RECORDER_MF_AUDIO_FILE_WRITER_H_

#include <windows.h>
#include <unknwn.h>
#include <mfidl.h>  // Must precede mfreadwrite.h.
#include <mfreadwrite.h>

#include <winrt/base.h>

#include <string>

#include "audio_file_writer.h"

namespace desktop_screen_recorder {

// Writes an M4A file (AAC in an MP4 container) with the Media Foundation
// Sink Writer.
class MfAudioFileWriter final : public IAudioFileWriter {
 public:
  // Throws RecorderErrorException(kEncoderUnavailable) if Media Foundation
  // cannot be started.
  explicit MfAudioFileWriter(std::wstring path);
  ~MfAudioFileWriter() override;  // Leaves an unfinalized file incomplete.

  MfAudioFileWriter(const MfAudioFileWriter&) = delete;
  MfAudioFileWriter& operator=(const MfAudioFileWriter&) = delete;

  void Open(const AudioStreamConfig& config) override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;
  void Finalize() override;

 private:
  std::wstring path_;
  AudioStreamConfig config_{};
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD stream_index_ = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MF_AUDIO_FILE_WRITER_H_
