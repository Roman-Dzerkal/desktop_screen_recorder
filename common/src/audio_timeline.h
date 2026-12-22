#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_TIMELINE_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_TIMELINE_H_

#include <cstdint>
#include <functional>
#include <vector>

#include "audio_source.h"

namespace desktop_screen_recorder {

// Turns timestamped audio packets into a gapless track that starts at
// |start_hns| (QPC time) and stays aligned with the video timeline:
// - a gap (the device sent nothing, e.g. no app was playing sound) is
//   filled with silence;
// - audio from before the start, or overlapping what was already written,
//   is dropped;
// - small timestamp jitter (under kToleranceHns) is ignored, so continuous
//   audio is written back to back without clicks.
// - audio captured while the recording is paused is dropped, and the time
//   after a pause follows on seamlessly.
// Heartbeats fill silence up to kHeartbeatLagHns before their time, leaving
// room for packets that are still on their way. Not thread-safe.
class AudioTimeline {
 public:
  static constexpr int64_t kToleranceHns = 300'000;      // 30 ms.
  static constexpr int64_t kHeartbeatLagHns = 2'000'000;  // 200 ms.
  static constexpr uint32_t kMaxChunkFrames = 4800;       // 100 ms at 48 kHz.

  // Receives consecutive chunks of at most kMaxChunkFrames frames;
  // |position| is the index of the first frame from the start.
  using Writer = std::function<void(const float* samples, uint32_t frames, int64_t position)>;

  AudioTimeline(AudioFormat format, int64_t start_hns, Writer write);

  void Push(const AudioPacket& packet);

  // Audio from QPC time |time_hns| on is left out until Resume(). Pausing
  // twice, or resuming while not paused, is ignored.
  void Pause(int64_t time_hns);
  void Resume(int64_t time_hns);

  // Pads with silence up to |duration_hns| from the start. Later packets
  // are ignored.
  void Finish(int64_t duration_hns);

  // Frames written so far.
  int64_t position() const { return position_; }

 private:
  struct PausedSpan {
    int64_t begin;  // QPC time.
    int64_t end;    // kOpen while paused.
  };
  static constexpr int64_t kOpen = INT64_MAX;

  // Time of the track at QPC |time_hns|: from the start, without the paused
  // time. Inside a pause, the time at which it began.
  int64_t RecordedHns(int64_t time_hns) const;
  int64_t FramesAt(int64_t time_hns) const;
  void PushPart(int64_t time_hns, const float* samples, int64_t frames, bool silent);
  void WriteSilence(int64_t frames);
  void Write(const float* samples, int64_t frames);

  AudioFormat format_;
  int64_t start_hns_;
  Writer write_;
  int64_t position_ = 0;
  bool finished_ = false;
  std::vector<float> silence_;
  std::vector<PausedSpan> paused_;  // In order; only the last may be open.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_TIMELINE_H_
