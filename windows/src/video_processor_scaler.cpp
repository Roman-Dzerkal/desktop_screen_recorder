#include "video_processor_scaler.h"

#include <algorithm>

#include "recorder_error.h"
#include "resolution_policy.h"

namespace desktop_screen_recorder {

namespace {

void Check(HRESULT hr, const char* message, ErrorCode code = ErrorCode::kEncoderUnavailable) {
  if (FAILED(hr)) throw RecorderErrorException(code, message, hr);
}

RECT ToRect(const FrameRect& r) {
  return {static_cast<LONG>(r.x), static_cast<LONG>(r.y), static_cast<LONG>(r.x + r.width),
          static_cast<LONG>(r.y + r.height)};
}

// |rect| clipped to a |content|-sized area at the origin.
FrameRect Clip(const FrameRect& rect, VideoSize content) {
  const uint32_t x = std::min(rect.x, content.width);
  const uint32_t y = std::min(rect.y, content.height);
  return {x, y, std::min(rect.width, content.width - x), std::min(rect.height, content.height - y)};
}

}  // namespace

VideoProcessorScaler::VideoProcessorScaler(winrt::com_ptr<ID3D11Device> device,
                                           VideoSize output, std::optional<FrameRect> crop)
    : device_(std::move(device)), output_(output), crop_(crop) {
  video_device_ = device_.try_as<ID3D11VideoDevice>();
  winrt::com_ptr<ID3D11DeviceContext> context;
  device_->GetImmediateContext(context.put());
  video_context_ = context.try_as<ID3D11VideoContext>();
  if (!video_device_ || !video_context_) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "The GPU has no video processor to scale frames.");
  }

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = output_.width;
  desc.Height = output_.height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_RENDER_TARGET;
  Check(device_->CreateTexture2D(&desc, nullptr, output_texture_.put()),
        "Failed to create the scaled frame texture.");
}

void VideoProcessorScaler::EnsureProcessor(uint32_t width, uint32_t height) {
  if (processor_ && width == input_width_ && height == input_height_) return;
  processor_ = nullptr;
  enumerator_ = nullptr;
  output_view_ = nullptr;
  input_view_ = nullptr;
  input_texture_ = nullptr;

  D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
  content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
  content.InputWidth = width;
  content.InputHeight = height;
  content.OutputWidth = output_.width;
  content.OutputHeight = output_.height;
  content.InputFrameRate = {1, 1};
  content.OutputFrameRate = {1, 1};
  content.Usage = D3D11_VIDEO_USAGE_OPTIMAL_QUALITY;
  Check(video_device_->CreateVideoProcessorEnumerator(&content, enumerator_.put()),
        "Failed to create the video processor enumerator.");

  UINT flags = 0;
  Check(enumerator_->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &flags),
        "Failed to query video processor formats.");
  if (!(flags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) ||
      !(flags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "The GPU video processor cannot scale BGRA frames.");
  }
  Check(video_device_->CreateVideoProcessor(enumerator_.get(), 0, processor_.put()),
        "Failed to create the video processor.");

  D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_desc{};
  output_desc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
  Check(video_device_->CreateVideoProcessorOutputView(output_texture_.get(), enumerator_.get(),
                                                      &output_desc, output_view_.put()),
        "Failed to create the video processor output view.");

  // Plain full-range RGB in and out, no driver "enhancements", black bars.
  D3D11_VIDEO_PROCESSOR_COLOR_SPACE color_space{};
  color_space.RGB_Range = 0;  // Full range.
  video_context_->VideoProcessorSetStreamColorSpace(processor_.get(), 0, &color_space);
  video_context_->VideoProcessorSetOutputColorSpace(processor_.get(), &color_space);
  video_context_->VideoProcessorSetStreamFrameFormat(processor_.get(), 0,
                                                     D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
  video_context_->VideoProcessorSetStreamAutoProcessingMode(processor_.get(), 0, FALSE);
  const D3D11_VIDEO_COLOR black{{0.0f, 0.0f, 0.0f, 1.0f}};
  video_context_->VideoProcessorSetOutputBackgroundColor(processor_.get(), FALSE, &black);
  const RECT target{0, 0, static_cast<LONG>(output_.width), static_cast<LONG>(output_.height)};
  video_context_->VideoProcessorSetOutputTargetRect(processor_.get(), TRUE, &target);

  input_width_ = width;
  input_height_ = height;
}

void VideoProcessorScaler::ClearOutput() {
  if (!clear_view_) {
    Check(device_->CreateRenderTargetView(output_texture_.get(), nullptr, clear_view_.put()),
          "Failed to create the scaled frame view.");
  }
  winrt::com_ptr<ID3D11DeviceContext> context;
  device_->GetImmediateContext(context.put());
  const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  context->ClearRenderTargetView(clear_view_.get(), black);
}

void VideoProcessorScaler::EnsureInputView(ID3D11Texture2D* frame) {
  // A view keeps its texture alive, so the pointer cannot be reused by
  // another texture while the view exists.
  if (input_view_ && frame == input_texture_) return;
  input_view_ = nullptr;
  D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc{};
  desc.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
  Check(video_device_->CreateVideoProcessorInputView(frame, enumerator_.get(), &desc,
                                                     input_view_.put()),
        "Failed to create the video processor input view.");
  input_texture_ = frame;
}

ID3D11Texture2D* VideoProcessorScaler::Process(ID3D11Texture2D* frame, VideoSize content) {
  D3D11_TEXTURE2D_DESC desc{};
  frame->GetDesc(&desc);
  EnsureProcessor(desc.Width, desc.Height);
  EnsureInputView(frame);

  content.width = std::min(content.width, desc.Width);
  content.height = std::min(content.height, desc.Height);
  const FrameRect source =
      Clip(crop_.value_or(FrameRect{0, 0, content.width, content.height}), content);
  const FrameRect destination = FitInside({source.width, source.height}, output_);

  if (source.width == 0 || source.height == 0 || destination.width == 0 ||
      destination.height == 0) {
    // Nothing to show. Some drivers crash on empty rectangles, so clear the
    // output instead of running the video processor.
    ClearOutput();
    return output_texture_.get();
  }
  const RECT source_rect = ToRect(source);
  const RECT destination_rect = ToRect(destination);
  video_context_->VideoProcessorSetStreamSourceRect(processor_.get(), 0, TRUE, &source_rect);
  video_context_->VideoProcessorSetStreamDestRect(processor_.get(), 0, TRUE, &destination_rect);

  D3D11_VIDEO_PROCESSOR_STREAM stream{};
  stream.Enable = TRUE;
  stream.pInputSurface = input_view_.get();
  Check(video_context_->VideoProcessorBlt(processor_.get(), output_view_.get(), 0, 1, &stream),
        "Failed to scale a frame.", ErrorCode::kRecordingFailed);
  return output_texture_.get();
}

}  // namespace desktop_screen_recorder
