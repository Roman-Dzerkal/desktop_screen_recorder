#ifndef DESKTOP_SCREEN_RECORDER_MF_GPU_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_MF_GPU_VIDEO_ENCODER_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>  // Must precede mfreadwrite.h.
#include <mfreadwrite.h>

#include <winrt/base.h>

#include <memory>
#include <optional>

#include "hardware_h264_encoder.h"
#include "media_encoder.h"
#include "tracked_texture_pool.h"

namespace desktop_screen_recorder {

// H.264 / MP4 encoder that never copies frames to system memory: NV12
// textures go straight to the GPU's hardware H.264 encoder
// (HardwareH264Encoder) and the Sink Writer only muxes the finished H.264
// into MP4 (and encodes the AAC track, IAudioSink, which may be fed from
// another thread than the video).
//
// Open() throws RecorderErrorException(kEncoderUnavailable) when frames are
// not NV12 or the GPU has no usable hardware encoder; callers fall back to
// MfVideoEncoder (FallbackVideoEncoder).
class MfGpuVideoEncoder final : public IMediaEncoder {
 public:
  explicit MfGpuVideoEncoder(winrt::com_ptr<ID3D11Device> device);
  ~MfGpuVideoEncoder() override;

  MfGpuVideoEncoder(const MfGpuVideoEncoder&) = delete;
  MfGpuVideoEncoder& operator=(const MfGpuVideoEncoder&) = delete;

  VideoSize Open(const VideoEncoderConfig& config) override;
  void WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns, int64_t duration_hns) override;
  void Finalize() override;
  EncoderInfo info() const override { return info_; }
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;

 private:
  void WriteEncoded(IMFSample* sample);
  void Close();

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  winrt::com_ptr<IMFDXGIDeviceManager> device_manager_;
  std::unique_ptr<TrackedTexturePool> pool_;
  std::unique_ptr<HardwareH264Encoder> encoder_;
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD video_stream_ = 0;
  DWORD audio_stream_ = 0;
  std::optional<AudioStreamConfig> audio_;
  uint32_t width_ = 0;
  uint32_t height_ = 0;
  EncoderInfo info_;  // Kept after Finalize().
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MF_GPU_VIDEO_ENCODER_H_
