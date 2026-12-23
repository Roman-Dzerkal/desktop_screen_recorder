#ifndef DESKTOP_SCREEN_RECORDER_OPENH264_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_OPENH264_ENCODER_H_

#include <gst/app/gstappsrc.h>

#include <memory>
#include <optional>

#include "audio_track.h"
#include "gst_pipeline.h"
#include "gst_ptr.h"
#include "media_encoder.h"

namespace desktop_screen_recorder {

// Encodes to H.264 with OpenH264, in software, and writes an MP4 file. The
// optional audio track is AAC.
class OpenH264Encoder final : public IMediaEncoder {
 public:
  OpenH264Encoder() = default;
  ~OpenH264Encoder() override;  // Leaves the file unfinished if not finalized.

  // Throws kEncoderUnavailable, naming the package to install, if an element
  // is missing, OpenH264 does not work or cannot encode this size.
  void Open(const VideoEncoderConfig& config) override;
  void WriteFrame(GstBuffer* frame, int64_t timestamp_hns, int64_t duration_hns) override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;
  void Finalize() override;
  EncoderInfo info() const override { return {false, "openh264enc"}; }

 private:
  GstElementPtr source_;
  std::optional<AudioTrack> audio_;
  std::unique_ptr<GstPipeline> pipeline_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_OPENH264_ENCODER_H_
