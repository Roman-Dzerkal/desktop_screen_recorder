#include "audio_file_writer_factory.h"

#include <windows.h>

#include "mf_audio_file_writer.h"
#include "recorder_error.h"
#include "wav_file_writer.h"

namespace desktop_screen_recorder {

namespace {

bool HasExtension(const std::wstring& path, const wchar_t* extension) {
  const size_t length = wcslen(extension);
  return path.size() > length &&
         CompareStringOrdinal(path.c_str() + path.size() - length, static_cast<int>(length),
                              extension, static_cast<int>(length), TRUE) == CSTR_EQUAL;
}

}  // namespace

std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::wstring& path) {
  if (HasExtension(path, L".m4a")) return std::make_unique<MfAudioFileWriter>(path);
  if (HasExtension(path, L".wav")) return std::make_unique<WavFileWriter>(path);
  throw RecorderErrorException(ErrorCode::kInvalidOutputPath,
                               "The separate audio file must be an .m4a or .wav file.");
}

}  // namespace desktop_screen_recorder
