#include "video_processor_scaler.h"

#include <algorithm>
#include <iterator>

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

DXGI_FORMAT DxgiFormat(PixelFormat format) {
  return format == PixelFormat::kNv12 ? DXGI_FORMAT_NV12 : DXGI_FORMAT_B8G8R8A8_UNORM;
}

// NV12 needs even sizes; at least 2x2.
VideoSize EvenSize(VideoSize size) {
  return {std::max<uint32_t>(size.width & ~1u, 2), std::max<uint32_t>(size.height & ~1u, 2)};
}

}  // namespace

bool CanOutputNv12(ID3D11Device* device) {
  UINT support = 0;
  if (FAILED(device->CheckFormatSupport(DXGI_FORMAT_NV12, &support)) ||
      !(support & D3D11_FORMAT_SUPPORT_RENDER_TARGET)) {
    return false;
  }
  winrt::com_ptr<ID3D11Device> owned;
  owned.copy_from(device);
  auto video_device = owned.try_as<ID3D11VideoDevice>();
  winrt::com_ptr<ID3D11DeviceContext> context;
  device->GetImmediateContext(context.put());
  if (!video_device || !context.try_as<ID3D11VideoContext1>()) return false;

  D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
  content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
  content.InputWidth = content.OutputWidth = 64;
  content.InputHeight = content.OutputHeight = 64;
  content.InputFrameRate = {1, 1};
  content.OutputFrameRate = {1, 1};
  content.Usage = D3D11_VIDEO_USAGE_OPTIMAL_QUALITY;
  winrt::com_ptr<ID3D11VideoProcessorEnumerator> enumerator;
  UINT input = 0;
  UINT output = 0;
  return SUCCEEDED(video_device->CreateVideoProcessorEnumerator(&content, enumerator.put())) &&
         SUCCEEDED(enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &input)) &&
         SUCCEEDED(enumerator->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &output)) &&
         (input & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) &&
         (output & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT);
}

VideoProcessorScaler::VideoProcessorScaler(winrt::com_ptr<ID3D11Device> device,
                                           VideoSize output, std::optional<FrameRect> crop,
                                           PixelFormat format)
    : device_(std::move(device)),
      output_(format == PixelFormat::kNv12 ? EvenSize(output) : output),
      crop_(crop),
      format_(format) {
  video_device_ = device_.try_as<ID3D11VideoDevice>();
  winrt::com_ptr<ID3D11DeviceContext> context;
  device_->GetImmediateContext(context.put());
  video_context_ = context.try_as<ID3D11VideoContext>();
  video_context1_ = context.try_as<ID3D11VideoContext1>();
  if (!video_device_ || !video_context_) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "The GPU has no video processor to scale frames.");
  }
  if (format_ == PixelFormat::kNv12 && !video_context1_) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "The GPU video processor cannot set NV12 color spaces.");
  }

  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = output_.width;
  desc.Height = output_.height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DxgiFormat(format_);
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

  UINT input_flags = 0;
  UINT output_flags = 0;
  Check(enumerator_->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &input_flags),
        "Failed to query video processor formats.");
  Check(enumerator_->CheckVideoProcessorFormat(DxgiFormat(format_), &output_flags),
        "Failed to query video processor formats.");
  if (!(input_flags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) ||
      !(output_flags & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 format_ == PixelFormat::kNv12
                                     ? "The GPU video processor cannot convert BGRA to NV12."
                                     : "The GPU video processor cannot scale BGRA frames.");
  }
  Check(video_device_->CreateVideoProcessor(enumerator_.get(), 0, processor_.put()),
        "Failed to create the video processor.");

  D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_desc{};
  output_desc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
  Check(video_device_->CreateVideoProcessorOutputView(output_texture_.get(), enumerator_.get(),
                                                      &output_desc, output_view_.put()),
        "Failed to create the video processor output view.");

  // No driver "enhancements".
  SetColorSpaces();
  video_context_->VideoProcessorSetStreamFrameFormat(processor_.get(), 0,
                                                     D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
  video_context_->VideoProcessorSetStreamAutoProcessingMode(processor_.get(), 0, FALSE);

  input_width_ = width;
  input_height_ = height;
}

void VideoProcessorScaler::SetColorSpaces() {
  if (format_ == PixelFormat::kNv12) {
    // Screen content is full-range sRGB-like RGB; H.264 players expect HD
    // video as BT.709 studio range with MPEG-2 (left) chroma siting.
    video_context1_->VideoProcessorSetStreamColorSpace1(processor_.get(), 0,
                                                        DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    video_context1_->VideoProcessorSetOutputColorSpace1(
        processor_.get(), DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709);
    return;
  }
  // Plain full-range RGB in and out.
  D3D11_VIDEO_PROCESSOR_COLOR_SPACE color_space{};
  color_space.RGB_Range = 0;  // Full range.
  video_context_->VideoProcessorSetStreamColorSpace(processor_.get(), 0, &color_space);
  video_context_->VideoProcessorSetOutputColorSpace(processor_.get(), &color_space);
}

void VideoProcessorScaler::ClearOutput() {
  // BGRA: one view, black. NV12: the Y plane (R8) to 16 and the interleaved
  // UV plane (R8G8) to 128, which is black in studio range.
  struct Plane {
    DXGI_FORMAT format;
    float value[4];
  };
  static constexpr Plane kBgraPlanes[] = {{DXGI_FORMAT_B8G8R8A8_UNORM, {0, 0, 0, 1}}};
  static constexpr Plane kNv12Planes[] = {
      {DXGI_FORMAT_R8_UNORM, {16 / 255.0f, 0, 0, 0}},
      {DXGI_FORMAT_R8G8_UNORM, {128 / 255.0f, 128 / 255.0f, 0, 0}}};
  const bool nv12 = format_ == PixelFormat::kNv12;
  const Plane* planes = nv12 ? kNv12Planes : kBgraPlanes;
  const size_t count = nv12 ? std::size(kNv12Planes) : std::size(kBgraPlanes);

  if (clear_views_.empty()) {
    for (size_t i = 0; i < count; ++i) {
      D3D11_RENDER_TARGET_VIEW_DESC desc{};
      desc.Format = planes[i].format;
      desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
      winrt::com_ptr<ID3D11RenderTargetView> view;
      Check(device_->CreateRenderTargetView(output_texture_.get(), &desc, view.put()),
            "Failed to create the scaled frame view.");
      clear_views_.push_back(std::move(view));
    }
  }
  winrt::com_ptr<ID3D11DeviceContext> context;
  device_->GetImmediateContext(context.put());
  for (size_t i = 0; i < count; ++i) {
    context->ClearRenderTargetView(clear_views_[i].get(), planes[i].value);
  }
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
  // The processor draws only inside the target rectangle. Black bars are
  // cleared by us: drivers fill the background of YCbCr output as Y = 0,
  // not studio-range black (16).
  if (destination.width != output_.width || destination.height != output_.height) {
    ClearOutput();
  }
  const RECT source_rect = ToRect(source);
  const RECT destination_rect = ToRect(destination);
  video_context_->VideoProcessorSetOutputTargetRect(processor_.get(), TRUE, &destination_rect);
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
