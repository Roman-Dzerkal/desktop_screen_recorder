#ifndef DESKTOP_SCREEN_RECORDER_GST_AUDIO_FILE_WRITER_H_
#define DESKTOP_SCREEN_RECORDER_GST_AUDIO_FILE_WRITER_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "audio_file_writer.h"
#include "audio_track.h"
#include "gst_pipeline.h"

namespace desktop_screen_recorder {

// Writes an audio track to an .m4a (AAC) or .wav (16-bit PCM) file.
class GstAudioFileWriter final : public IAudioFileWriter {
 public:
  enum class Format { kM4a, kWav };

  GstAudioFileWriter(std::string path, Format format);
  ~GstAudioFileWriter() override;  // Leaves the file unfinished if not finalized.

  void Open(const AudioStreamConfig& config) override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;
  void Finalize() override;

 private:
  const std::string path_;
  const Format format_;
  uint32_t frame_bytes_ = 0;
  uint64_t bytes_ = 0;  // Written so far, as PCM.
  std::optional<AudioTrack> track_;
  std::unique_ptr<GstPipeline> pipeline_;
};

// Picks the format by the extension of |path| (case-insensitive). Throws
// RecorderErrorException(kInvalidOutputPath) if it is not .m4a or .wav.
std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::string& path);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GST_AUDIO_FILE_WRITER_H_
