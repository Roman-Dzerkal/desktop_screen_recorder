#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_H_

#include <cstdint>
#include <initializer_list>
#include <vector>

#include "audio_sink.h"
#include "gst_pipeline.h"
#include "gst_ptr.h"

namespace desktop_screen_recorder {

// Feeds an audio track into a GStreamer pipeline.
class AudioTrack {
 public:
  // An AAC track for an MP4 muxer. Throws
  // RecorderErrorException(kEncoderUnavailable).
  static AudioTrack Aac(const AudioStreamConfig& config);
  // 16-bit PCM.
  static AudioTrack Pcm(const AudioStreamConfig& config);

  // Adds the elements of the track to |pipeline| and links them to |target|.
  void AddTo(GstPipeline& pipeline, GstElement* target) const;

  // Queues the next frames; never waits. Throws the error of |pipeline|.
  void Write(const GstPipeline& pipeline, const float* samples, uint32_t frames);
  void End();

 private:
  AudioTrack(const AudioStreamConfig& config, uint32_t encoder_delay, uint32_t padding);
  GstFlowReturn Push(const int16_t* samples, uint32_t frames);

  AudioStreamConfig config_;
  uint32_t skip_;     // Frames at the start that are still to be left out.
  uint32_t padding_;  // Frames of silence at the end.
  int64_t position_ = 0;
  std::vector<int16_t> buffer_;
  std::vector<GstElementPtr> elements_;  // The first is the appsrc.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_TRACK_H_
