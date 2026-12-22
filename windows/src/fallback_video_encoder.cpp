#include "fallback_video_encoder.h"

#include "recorder_error.h"

namespace desktop_screen_recorder {

FallbackVideoEncoder::FallbackVideoEncoder(std::unique_ptr<IMediaEncoder> primary,
                                           Factory fallback)
    : encoder_(std::move(primary)), fallback_(std::move(fallback)) {}

VideoSize FallbackVideoEncoder::Open(const VideoEncoderConfig& config) {
  try {
    const VideoSize size = encoder_->Open(config);
    opened_ = true;
    return size;
  } catch (const RecorderErrorException& e) {
    if (e.error().code != ErrorCode::kEncoderUnavailable || !fallback_) throw;
  }
  encoder_.reset();  // Frees the primary's GPU and encoder resources first.
  encoder_ = fallback_();
  fell_back_ = true;
  const VideoSize size = encoder_->Open(config);
  opened_ = true;
  return size;
}

IMediaEncoder& FallbackVideoEncoder::Active() const {
  if (!opened_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The encoder is not open.");
  }
  return *encoder_;
}

void FallbackVideoEncoder::WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                                      int64_t duration_hns) {
  Active().WriteFrame(frame, timestamp_hns, duration_hns);
}

void FallbackVideoEncoder::Finalize() {
  if (!opened_) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed, "The encoder is not open.");
  }
  encoder_->Finalize();
}

EncoderInfo FallbackVideoEncoder::info() const { return opened_ ? encoder_->info() : EncoderInfo{}; }

void FallbackVideoEncoder::WriteAudio(const float* samples, uint32_t frames,
                                      int64_t timestamp_hns) {
  Active().WriteAudio(samples, frames, timestamp_hns);
}

}  // namespace desktop_screen_recorder
