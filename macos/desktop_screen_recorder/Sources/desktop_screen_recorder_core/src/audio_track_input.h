#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_INPUT_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_INPUT_H_

#import <AVFoundation/AVFoundation.h>

#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>

#include "audio_sink.h"
#include "cf_ptr.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// How an audio track is stored.
enum class AudioTrackFormat {
  kAac,    // MPEG-4 AAC at AudioStreamConfig::bitrate.
  kPcm16,  // 16-bit integer PCM (for WAV).
};

// An audio track of an AVAssetWriter, fed with float interleaved PCM: an
// IAudioSink for the session's AudioRecorder. Samples that come before the
// writer has started, or while the input is not ready, wait in a queue: the
// capture thread is never blocked. Its own lock: the video may be appended
// from another thread at the same time.
class AudioTrackInput final : public IAudioSink {
 public:
  AudioTrackInput(const AudioStreamConfig& config, AudioTrackFormat format);

  // Add it to the writer before it starts writing.
  AVAssetWriterInput* input() const { return input_; }

  // The writer has started its session at time 0: queued samples go in.
  void WriterStarted();

  // Converts and appends (or queues) |frames| frames at |timestamp_hns| from
  // the start. Throws RecorderErrorException(kRecordingFailed) if the writer
  // refused an earlier one.
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;

  // Appends what is queued, waiting up to 5 s for the input, and marks the
  // track finished. Throws RecorderErrorException(kFinalizationFailed).
  void Finish();

 private:
  void WriteAudioInPool(const float* samples, uint32_t frames, int64_t timestamp_hns);
  // Appends queued samples while the input takes them. Under the lock.
  void FlushLocked();

  const AudioStreamConfig config_;
  AVAssetWriterInput* input_;
  CfPtr<CMAudioFormatDescriptionRef> format_;

  std::mutex mutex_;
  bool started_ = false;
  bool finished_ = false;
  std::deque<CfPtr<CMSampleBufferRef>> queue_;
  std::optional<RecorderError> error_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_INPUT_H_
