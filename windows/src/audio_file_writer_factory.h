#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_FACTORY_H_

#include <memory>
#include <string>

#include "audio_file_writer.h"

namespace desktop_screen_recorder {

// Picks the writer by the file extension (case-insensitive): .m4a writes
// AAC, .wav writes 16-bit PCM. Throws RecorderErrorException
// (kInvalidOutputPath) for any other extension.
std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::wstring& path);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_FACTORY_H_
