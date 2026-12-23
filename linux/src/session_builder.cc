#include "session_builder.h"

#include <string>
#include <utility>

#include "gst_audio_file_writer.h"
#include "gst_frame_converter.h"
#include "openh264_encoder.h"

namespace desktop_screen_recorder {

SessionAudio BuildAudio(const RecordingOptions& options, const AudioSourceFactory& sources) {
  SessionAudio audio;
  if (!options.audio) return audio;
  audio.recorder = std::make_unique<AudioRecorder>(sources(*options.audio));
  const std::string& path = options.audio->separate_audio_path;
  if (!path.empty()) audio.file = CreateAudioFileWriter(path);
  return audio;
}

std::unique_ptr<IRecordingSession> BuildSession(std::unique_ptr<ICaptureSource> capture,
                                                SessionAudio audio,
                                                const RecordingOptions& options) {
  const VideoSize source = capture->size();
  auto processor = std::make_unique<GstFrameConverter>(
      FitResolution(source.width, source.height, options.resolution));
  return std::make_unique<LinuxRecordingSession>(
      std::move(capture), std::move(processor), std::make_unique<OpenH264Encoder>(),
      std::move(audio));
}

}  // namespace desktop_screen_recorder
