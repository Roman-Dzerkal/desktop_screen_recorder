#ifndef DESKTOP_SCREEN_RECORDER_VIDEO_PROCESSOR_SCALER_H_
#define DESKTOP_SCREEN_RECORDER_VIDEO_PROCESSOR_SCALER_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11_1.h>

#include <winrt/base.h>

#include <optional>
#include <vector>

#include "frame_processor.h"

namespace desktop_screen_recorder {

// Crops, scales and letterboxes frames with the D3D11 video processor, which
// runs on the GPU's fixed-function video hardware.
//
// The source area is |crop| if given, otherwise the frame content; it is
// clipped to the content. It is scaled to fit the output keeping its aspect
// ratio, centered, with black bars where it does not fill the output.
// With PixelFormat::kNv12 the same pass converts to NV12 (BT.709, studio
// range) and the output size is rounded down to even.
// Whether |device| can convert BGRA frames to NV12 with VideoProcessorScaler.
// False on GPUs without a video processor (e.g. WARP) or NV12 output.
bool CanOutputNv12(ID3D11Device* device);

class VideoProcessorScaler final : public IFrameProcessor {
 public:
  // Throws RecorderErrorException(kEncoderUnavailable) if the device has no
  // video processor that converts BGRA to |format|.
  VideoProcessorScaler(winrt::com_ptr<ID3D11Device> device, VideoSize output,
                       std::optional<FrameRect> crop = std::nullopt,
                       PixelFormat format = PixelFormat::kBgra);

  VideoProcessorScaler(const VideoProcessorScaler&) = delete;
  VideoProcessorScaler& operator=(const VideoProcessorScaler&) = delete;

  VideoSize output_size() const override { return output_; }
  PixelFormat output_format() const override { return format_; }
  ID3D11Texture2D* Process(ID3D11Texture2D* frame, VideoSize content) override;

 private:
  // (Re)creates the processor for input textures of |width| x |height|.
  void EnsureProcessor(uint32_t width, uint32_t height);
  void EnsureInputView(ID3D11Texture2D* frame);
  void SetColorSpaces();
  // Fills the output with black.
  void ClearOutput();

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11VideoDevice> video_device_;
  winrt::com_ptr<ID3D11VideoContext> video_context_;
  winrt::com_ptr<ID3D11VideoContext1> video_context1_;  // For NV12 color spaces.
  VideoSize output_;
  std::optional<FrameRect> crop_;
  PixelFormat format_;

  uint32_t input_width_ = 0;
  uint32_t input_height_ = 0;
  winrt::com_ptr<ID3D11VideoProcessorEnumerator> enumerator_;
  winrt::com_ptr<ID3D11VideoProcessor> processor_;
  winrt::com_ptr<ID3D11Texture2D> output_texture_;
  winrt::com_ptr<ID3D11VideoProcessorOutputView> output_view_;
  ID3D11Texture2D* input_texture_ = nullptr;  // Identity of |input_view_|.
  winrt::com_ptr<ID3D11VideoProcessorInputView> input_view_;
  // Views used to clear the output: one for BGRA, the Y and UV planes for NV12.
  std::vector<winrt::com_ptr<ID3D11RenderTargetView>> clear_views_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_VIDEO_PROCESSOR_SCALER_H_
