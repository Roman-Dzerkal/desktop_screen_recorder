#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_H_

#include "audio_sink.h"

namespace desktop_screen_recorder {

// Writes an audio track to its own file, whose path is given at creation.
class IAudioFileWriter : public IAudioSink {
 public:
  // Creates the file. Throws RecorderErrorException (kFileAccessDenied,
  // kInvalidOutputPath, kEncoderUnavailable); no half-created file is left.
  virtual void Open(const AudioStreamConfig& config) = 0;

  // Completes the file. Nothing can be written afterwards.
  // Throws RecorderErrorException(kFinalizationFailed).
  virtual void Finalize() = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_FILE_WRITER_H_
