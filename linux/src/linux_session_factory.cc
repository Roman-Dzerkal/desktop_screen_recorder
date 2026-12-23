#include "linux_session_factory.h"

#include <string>
#include <utility>

#include "gst_audio_file_writer.h"
#include "gst_frame_converter.h"
#include "linux_recording_session.h"
#include "openh264_encoder.h"

namespace desktop_screen_recorder {

namespace {

SessionAudio BuildAudio(const RecordingOptions& options, const AudioSourceFactory& sources) {
  SessionAudio audio;
  if (!options.audio) return audio;
  audio.recorder = std::make_unique<AudioRecorder>(sources(*options.audio));
  const std::string& path = options.audio->separate_audio_path;
  if (!path.empty()) audio.file = CreateAudioFileWriter(path);
  return audio;
}

}  // namespace

LinuxSessionFactory::LinuxSessionFactory(std::shared_ptr<const ICaptureFactory> captures,
                                         AudioSourceFactory audio)
    : captures_(std::move(captures)), audio_(std::move(audio)) {}

std::unique_ptr<IRecordingSession> LinuxSessionFactory::Create(
    const RecordingOptions& options) const {
  // First, because the capture may ask the user: a missing microphone must not
  // cost them a choice.
  SessionAudio audio = BuildAudio(options, audio_);
  auto capture = captures_->Create(options.source, {options.show_cursor, options.fps});
  const VideoSize source = capture->size();
  auto processor = std::make_unique<GstFrameConverter>(
      FitResolution(source.width, source.height, options.resolution));
  return std::make_unique<LinuxRecordingSession>(
      std::move(capture), std::move(processor), std::make_unique<OpenH264Encoder>(),
      std::move(audio));
}

}  // namespace desktop_screen_recorder
