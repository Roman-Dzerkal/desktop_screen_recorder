#ifndef DESKTOP_SCREEN_RECORDER_MF_VIDEO_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_MF_VIDEO_ENCODER_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>  // Must precede mfreadwrite.h.
#include <mfreadwrite.h>

#include <winrt/base.h>

#include "audio_sink.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// H.264 / MP4 encoder based on the Media Foundation Sink Writer.
//
// Frames are read back from the GPU into system memory and the Sink Writer
// encodes them. NV12 frames (converted on the GPU) go to the encoder as they
// are; RGB32 frames are converted to NV12 by the Sink Writer on the CPU. With |allow_hardware| a hardware encoder
// is tried first, then the software one.
//
// With VideoEncoderConfig::audio it also writes an AAC track (IAudioSink),
// which may be fed from another thread than the video.
class MfVideoEncoder final : public IVideoEncoder, public IAudioSink {
 public:
  // Throws RecorderErrorException(kEncoderUnavailable) if Media Foundation
  // cannot be started.
  // |allow_hardware| = false forces the software H.264 encoder.
  explicit MfVideoEncoder(winrt::com_ptr<ID3D11Device> device,
                          bool allow_hardware = true);
  ~MfVideoEncoder() override;

  MfVideoEncoder(const MfVideoEncoder&) = delete;
  MfVideoEncoder& operator=(const MfVideoEncoder&) = delete;

  VideoSize Open(const VideoEncoderConfig& config) override;
  void WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                  int64_t duration_hns) override;
  void Finalize() override;
  EncoderInfo info() const override { return info_; }
  void WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) override;

  // Whether the Sink Writer picked a hardware H.264 encoder. Valid after a
  // successful Open(); false when |allow_hardware| is false or no hardware
  // encoder could be used.
  bool is_hardware() const { return is_hardware_; }

 private:
  HRESULT CreateWriter(const std::wstring& path, bool hardware);
  // Inspects the encoder MFT that |writer_| uses.
  EncoderInfo InspectEncoder() const;
  HRESULT EnsureDeviceManager();
  void EnsureStagingTexture();

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  winrt::com_ptr<ID3D11Texture2D> staging_;
  winrt::com_ptr<IMFDXGIDeviceManager> device_manager_;
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD stream_index_ = 0;
  DWORD audio_stream_index_ = 0;
  std::optional<AudioStreamConfig> audio_;
  PixelFormat format_ = PixelFormat::kBgra;
  uint32_t width_ = 0;
  uint32_t height_ = 0;
  uint32_t fps_ = 0;
  uint32_t bitrate_ = 0;
  bool allow_hardware_;
  bool is_hardware_ = false;
  EncoderInfo info_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MF_VIDEO_ENCODER_H_
