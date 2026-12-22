#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "audio_mixer.h"
#include "audio_sink.h"
#include "audio_source.h"
#include "audio_timeline.h"

namespace desktop_screen_recorder {

// Records the audio track of a recording: captures from one or more
// sources (e.g. system audio and a microphone), aligns each to the
// recording's timeline, mixes them and writes the result to a sink.
class AudioRecorder {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;

  // All sources must have the same format.
  explicit AudioRecorder(std::vector<std::unique_ptr<IAudioSource>> sources);
  explicit AudioRecorder(std::unique_ptr<IAudioSource> source);
  ~AudioRecorder();  // Stops capturing; the track is left unfinished.

  AudioRecorder(const AudioRecorder&) = delete;
  AudioRecorder& operator=(const AudioRecorder&) = delete;

  AudioFormat format() const { return sources_.front()->format(); }

  // Starts capturing into |sink| (which must outlive the recorder) with
  // position 0 at QPC time |start_hns|. A failure later, including one of
  // the sink, is reported once to |on_error| from a capture thread. Throws
  // RecorderErrorException; then no source is left running.
  void Start(IAudioSink* sink, int64_t start_hns, ErrorHandler on_error);

  // Leaves out the audio captured from QPC time |time_hns| until Resume();
  // the track then follows on seamlessly. Sources keep running.
  void Pause(int64_t time_hns);
  void Resume(int64_t time_hns);

  // Stops capturing and pads the track with silence to |duration_hns|.
  // Throws the sink's RecorderErrorException.
  void Finish(int64_t duration_hns);

 private:
  void StopSources();

  std::vector<std::unique_ptr<IAudioSource>> sources_;
  IAudioSink* sink_ = nullptr;
  std::mutex mutex_;  // Guards everything below; packets come from several threads.
  std::optional<AudioMixer> mixer_;
  std::vector<AudioTimeline> timelines_;  // One per source.
  bool failed_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_
