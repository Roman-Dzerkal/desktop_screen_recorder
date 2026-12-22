#ifndef DESKTOP_SCREEN_RECORDER_FALLBACK_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_FALLBACK_VIDEO_ENCODER_H_

#include <functional>
#include <memory>

#include "media_encoder.h"

namespace desktop_screen_recorder {

// Opens |primary|; if it reports kEncoderUnavailable (e.g. no hardware
// encoder takes GPU frames), creates the encoder from |fallback| and uses
// that instead. Other errors, such as a bad output path, are thrown as they
// are. After Open() every call goes to the encoder that opened.
class FallbackVideoEncoder final : public IMediaEncoder {
 public:
  using Factory = std::function<std::unique_ptr<IMediaEncoder>()>;

  FallbackVideoEncoder(std::unique_ptr<IMediaEncoder> primary, Factory fallback);

  VideoSize Open(const VideoEncoderConfig& config) override;
  void WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns, int64_t duration_hns) override;
  void Finalize() override;
  EncoderInfo info() const override;
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;

  // Whether the fallback encoder is in use. Valid after Open().
  bool fell_back() const { return fell_back_; }

 private:
  IMediaEncoder& Active() const;

  std::unique_ptr<IMediaEncoder> encoder_;
  Factory fallback_;
  bool opened_ = false;
  bool fell_back_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_FALLBACK_VIDEO_ENCODER_H_
