#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

#include "audio_sink.h"
#include "audio_source.h"
#include "audio_timeline.h"

namespace desktop_screen_recorder {

// Records the audio track of a recording: captures from |source|, aligns
// the packets to the recording's timeline and writes them to a sink.
class AudioRecorder {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;

  explicit AudioRecorder(std::unique_ptr<IAudioSource> source);
  ~AudioRecorder();  // Stops capturing; the track is left unfinished.

  AudioRecorder(const AudioRecorder&) = delete;
  AudioRecorder& operator=(const AudioRecorder&) = delete;

  AudioFormat format() const { return source_->format(); }

  // Starts capturing into |sink| (which must outlive the recorder) with
  // position 0 at QPC time |start_hns|. A failure later, including one of
  // the sink, is reported once to |on_error| from the capture thread.
  // Throws RecorderErrorException.
  void Start(IAudioSink* sink, int64_t start_hns, ErrorHandler on_error);

  // Stops capturing and pads the track with silence to |duration_hns|.
  // Throws the sink's RecorderErrorException.
  void Finish(int64_t duration_hns);

 private:
  void Write(const float* samples, uint32_t frames, int64_t position);

  std::unique_ptr<IAudioSource> source_;
  IAudioSink* sink_ = nullptr;
  std::optional<AudioTimeline> timeline_;
  std::mutex mutex_;  // Guards |failed_| and the timeline after Stop().
  bool failed_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_RECORDER_H_
