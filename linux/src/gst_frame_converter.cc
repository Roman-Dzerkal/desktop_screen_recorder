#include "gst_frame_converter.h"

#include "gst_pipeline.h"
#include "recorder_error.h"
#include "resolution_policy.h"

namespace desktop_screen_recorder {

namespace {

constexpr uint32_t kRoundingPixels = 4;

VideoSize RoundDownToEven(VideoSize size) { return {size.width & ~1u, size.height & ~1u}; }

bool operator==(const FrameRect& a, const FrameRect& b) {
  return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

[[noreturn]] void Fail(const char* message) {
  throw RecorderErrorException(ErrorCode::kRecordingFailed, message);
}

}  // namespace

GstVideoInfo EncoderInputInfo(VideoSize size, uint32_t fps) {
  GstVideoInfo info;
  gst_video_info_set_format(&info, GST_VIDEO_FORMAT_I420, size.width, size.height);
  gst_video_colorimetry_from_string(&info.colorimetry, GST_VIDEO_COLORIMETRY_BT709);
  GST_VIDEO_INFO_FPS_N(&info) = static_cast<gint>(fps);
  GST_VIDEO_INFO_FPS_D(&info) = 1;
  return info;
}

GstFrameConverter::GstFrameConverter(VideoSize output) : output_(RoundDownToEven(output)) {
  EnsureGStreamerStarted();
  gst_video_info_init(&input_info_);
  output_info_ = EncoderInputInfo(output_, 0);
  pool_.reset(gst_video_buffer_pool_new());
  GstStructure* config = gst_buffer_pool_get_config(pool_.get());
  const GstCapsPtr caps(gst_video_info_to_caps(&output_info_));
  gst_buffer_pool_config_set_params(config, caps.get(),
                                    static_cast<guint>(GST_VIDEO_INFO_SIZE(&output_info_)), 0, 0);
  if (!gst_buffer_pool_set_config(pool_.get(), config) ||
      !gst_buffer_pool_set_active(pool_.get(), TRUE)) {
    Fail("Failed to create the video frame buffers.");
  }
}

GstFrameConverter::~GstFrameConverter() { gst_buffer_pool_set_active(pool_.get(), FALSE); }

void GstFrameConverter::Configure(const GstVideoInfo& info, const FrameRect& content) {
  if (converter_ && gst_video_info_is_equal(&input_info_, &info) && content_ == content) return;
  converter_.reset();

  // An odd row or column is cut off, not scaled away: scaling by one pixel
  // would blur the whole picture.
  const VideoSize even = RoundDownToEven({content.width, content.height});
  FrameRect source = content;
  FrameRect target{0, 0, output_.width, output_.height};
  if (even.width == output_.width && even.height == output_.height) {
    source.width = even.width;
    source.height = even.height;
  } else {
    target = FitInside({content.width, content.height}, output_);
    // The chroma planes have half the size.
    target = {target.x & ~1u, target.y & ~1u, target.width & ~1u, target.height & ~1u};
    // Rounding the video size to even numbers must not leave thin black bars.
    if (output_.width - target.width <= kRoundingPixels &&
        output_.height - target.height <= kRoundingPixels) {
      target = {0, 0, output_.width, output_.height};
    }
  }
  if (source.width == 0 || source.height == 0 || target.width == 0 || target.height == 0) {
    Fail("The captured frame is empty.");
  }

  GstStructure* config = gst_structure_new(
      "config", GST_VIDEO_CONVERTER_OPT_SRC_X, G_TYPE_INT, static_cast<gint>(source.x),
      GST_VIDEO_CONVERTER_OPT_SRC_Y, G_TYPE_INT, static_cast<gint>(source.y),
      GST_VIDEO_CONVERTER_OPT_SRC_WIDTH, G_TYPE_INT, static_cast<gint>(source.width),
      GST_VIDEO_CONVERTER_OPT_SRC_HEIGHT, G_TYPE_INT, static_cast<gint>(source.height),
      GST_VIDEO_CONVERTER_OPT_DEST_X, G_TYPE_INT, static_cast<gint>(target.x),
      GST_VIDEO_CONVERTER_OPT_DEST_Y, G_TYPE_INT, static_cast<gint>(target.y),
      GST_VIDEO_CONVERTER_OPT_DEST_WIDTH, G_TYPE_INT, static_cast<gint>(target.width),
      GST_VIDEO_CONVERTER_OPT_DEST_HEIGHT, G_TYPE_INT, static_cast<gint>(target.height),
      GST_VIDEO_CONVERTER_OPT_FILL_BORDER, G_TYPE_BOOLEAN, TRUE,
      GST_VIDEO_CONVERTER_OPT_BORDER_ARGB, G_TYPE_UINT, 0xff000000u,
      GST_VIDEO_CONVERTER_OPT_RESAMPLER_METHOD, GST_TYPE_VIDEO_RESAMPLER_METHOD,
      GST_VIDEO_RESAMPLER_METHOD_LINEAR, nullptr);
  GstVideoInfo input = info;
  // The converter wants equal rates. A screen cast has a variable one (0/1),
  // and the session decides when a frame is shown anyway.
  GST_VIDEO_INFO_FPS_N(&input) = GST_VIDEO_INFO_FPS_N(&output_info_);
  GST_VIDEO_INFO_FPS_D(&input) = GST_VIDEO_INFO_FPS_D(&output_info_);
  converter_.reset(gst_video_converter_new(&input, &output_info_, config));
  if (!converter_) Fail("The captured pixel format is not supported.");
  input_info_ = info;
  content_ = content;
}

GstBuffer* GstFrameConverter::Process(const FrameSnapshot& frame) {
  if (converted_ && converted_sequence_ == frame.sequence) return converted_.get();

  Configure(frame.info, frame.content);
  GstBuffer* buffer = nullptr;
  if (gst_buffer_pool_acquire_buffer(pool_.get(), &buffer, nullptr) != GST_FLOW_OK) {
    Fail("No memory for a video frame.");
  }
  GstBufferPtr output(buffer);

  GstVideoFrame in;
  GstVideoInfo input = frame.info;
  if (!gst_video_frame_map(&in, &input, frame.buffer.get(), GST_MAP_READ)) {
    Fail("The captured frame could not be read.");
  }
  GstVideoFrame out;
  if (!gst_video_frame_map(&out, &output_info_, output.get(), GST_MAP_WRITE)) {
    gst_video_frame_unmap(&in);
    Fail("The video frame could not be written.");
  }
  gst_video_converter_frame(converter_.get(), &in, &out);
  gst_video_frame_unmap(&out);
  gst_video_frame_unmap(&in);

  converted_ = std::move(output);
  converted_sequence_ = frame.sequence;
  return converted_.get();
}

}  // namespace desktop_screen_recorder
