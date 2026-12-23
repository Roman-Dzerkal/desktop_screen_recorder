#ifndef DESKTOP_SCREEN_RECORDER_AV_AUDIO_FILE_WRITER_H_
#define DESKTOP_SCREEN_RECORDER_AV_AUDIO_FILE_WRITER_H_

#import <AVFoundation/AVFoundation.h>

#include <memory>
#include <string>

#include "audio_file_writer.h"
#include "audio_track_input.h"

namespace desktop_screen_recorder {

// The separate audio file: an AVAssetWriter with one AudioTrackInput, AAC in
// an .m4a or 16-bit PCM in a .wav.
class AvAudioFileWriter final : public IAudioFileWriter {
 public:
  AvAudioFileWriter(std::string path, AudioTrackFormat format);
  // Discards an unfinished file.
  ~AvAudioFileWriter() override;

  void Open(const AudioStreamConfig& config) override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;
  void Finalize() override;

 private:
  const std::string path_;
  const AudioTrackFormat format_;
  AVAssetWriter* writer_ = nil;
  std::unique_ptr<AudioTrackInput> track_;
};

// The writer for |path| by its extension: .m4a (AAC) or .wav (PCM), any case.
// Throws RecorderErrorException(kInvalidOutputPath) for others.
std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::string& path);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AV_AUDIO_FILE_WRITER_H_
