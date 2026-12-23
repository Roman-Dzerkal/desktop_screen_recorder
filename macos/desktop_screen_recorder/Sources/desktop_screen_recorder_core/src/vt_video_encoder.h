#ifndef DESKTOP_SCREEN_RECORDER_VT_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_VT_VIDEO_ENCODER_H_

#import <AVFoundation/AVFoundation.h>
#import <VideoToolbox/VideoToolbox.h>

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>

#include "audio_track_input.h"
#include "media_encoder.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// H.264 with a VTCompressionSession; AVAssetWriter only puts the encoded
// samples into the MP4. The software encoder is Apple's
// (com.apple.videotoolbox.videoencoder.h264); with |hardware| VideoToolbox
// picks the hardware encoder and falls back to software where there is
// none. High profile, an average bitrate, a key frame
// every 2 s, no B-frames, BT.709 color tags. With VideoEncoderConfig::audio
// also an AAC track (AudioTrackInput).
class VtVideoEncoder final : public IMediaEncoder {
 public:
  VtVideoEncoder() = default;
  // Discards an unfinished file.
  ~VtVideoEncoder() override;

  VtVideoEncoder(const VtVideoEncoder&) = delete;
  VtVideoEncoder& operator=(const VtVideoEncoder&) = delete;

  void Open(const VideoEncoderConfig& config) override;
  void WriteFrame(CVPixelBufferRef frame, int64_t timestamp_hns, int64_t duration_hns) override;
  void Finalize() override;
  EncoderInfo info() const override { return info_; }
  // From any thread. Throws RecorderErrorException.
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;

 private:
  static void OnEncoded(void* encoder, void* frame, OSStatus status, VTEncodeInfoFlags flags,
                        CMSampleBufferRef sample);
  void Append(OSStatus status, CMSampleBufferRef sample);
  // Adds the inputs and starts writing, at the first encoded sample.
  void StartWriter(CMSampleBufferRef first);
  void FailLocked(RecorderError error);
  void Release();

  VTCompressionSessionRef session_ = nullptr;
  std::unique_ptr<AudioTrackInput> audio_;  // Set in Open(); has its own lock.
  EncoderInfo info_;
  bool finalized_ = false;

  std::mutex mutex_;  // Guards everything below.
  std::condition_variable done_;
  AVAssetWriter* writer_ = nil;
  AVAssetWriterInput* input_ = nil;
  int in_flight_ = 0;  // Frames given to VideoToolbox and not yet written.
  std::optional<RecorderError> error_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_VT_VIDEO_ENCODER_H_
