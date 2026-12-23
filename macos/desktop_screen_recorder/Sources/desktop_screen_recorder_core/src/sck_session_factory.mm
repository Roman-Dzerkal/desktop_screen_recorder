#include "sck_session_factory.h"

#include <string>
#include <utility>

#include "av_audio_file_writer.h"
#include "mac_recording_session.h"
#include "presence_watched_capture.h"
#include "sck_capture.h"
#include "stream_configuration.h"
#include "vt_video_encoder.h"

namespace desktop_screen_recorder {

namespace {

// A stream of the plan's content at the video size, watched for the content
// going away where the stream does not tell.
std::pair<std::unique_ptr<ICaptureSource>, VideoSize> CaptureFor(const ContentPlan& plan,
                                                                 const RecordingOptions& options) {
  // An odd row or column of a region is cut off, not scaled away (as on
  // Linux).
  const uint32_t width = plan.region ? plan.size.width & ~1u : plan.size.width;
  const uint32_t height = plan.region ? plan.size.height & ~1u : plan.size.height;
  // Fixed at the start: a resized window is fitted in with black bars.
  const VideoSize size = VideoSizeFor({width, height}, options.resolution);
  std::unique_ptr<ICaptureSource> capture = std::make_unique<SckCapture>(
      plan.filter, MakeStreamConfiguration(size, options.fps, options.show_cursor,
                                           plan.SourceRect(width, height)));
  if (plan.present) {
    capture = std::make_unique<PresenceWatchedCapture>(std::move(capture), plan.present);
  }
  return {std::move(capture), size};
}

SessionAudio BuildAudio(const RecordingOptions& options,
                        const SckSessionFactory::AudioSourceFactory& sources) {
  SessionAudio audio;
  if (!options.audio) return audio;
  const std::string& path = options.audio->separate_audio_path;
  if (!path.empty()) audio.file = CreateAudioFileWriter(path);
  audio.recorder = std::make_unique<AudioRecorder>(sources(*options.audio));
  return audio;
}

}  // namespace

SckSessionFactory::SckSessionFactory(std::shared_ptr<const IMonitorProvider> monitors,
                                     std::shared_ptr<RememberingPicker> picker,
                                     AudioSourceFactory audio)
    : planner_(std::move(monitors), std::move(picker)), audio_(std::move(audio)) {}

std::unique_ptr<IRecordingSession> SckSessionFactory::Create(
    const RecordingOptions& options) const {
  @autoreleasepool {
    // The audio first: a missing microphone must not cost the user a choice
    // in the system picker.
    SessionAudio audio = BuildAudio(options, audio_);
    auto [capture, size] = CaptureFor(planner_.Plan(options.source), options);
    return std::make_unique<MacRecordingSession>(std::move(capture),
                                                 std::make_unique<VtVideoEncoder>(), size,
                                                 std::move(audio));
  }
}

}  // namespace desktop_screen_recorder
