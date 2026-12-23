#include "image_converter.h"

#include <memory>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

struct ConverterFree {
  void operator()(GstVideoConverter* converter) const { gst_video_converter_free(converter); }
};

[[noreturn]] void Fail(const char* message) {
  throw RecorderErrorException(ErrorCode::kCaptureUnavailable, message);
}

}  // namespace

BgraImage ConvertToImage(const FrameSnapshot& frame, VideoSize size) {
  GstVideoInfo input = frame.info;
  GstVideoInfo output;
  gst_video_info_set_format(&output, GST_VIDEO_FORMAT_BGRx, size.width, size.height);
  // The converter wants equal rates; a single picture has none.
  GST_VIDEO_INFO_FPS_N(&input) = GST_VIDEO_INFO_FPS_N(&output);
  GST_VIDEO_INFO_FPS_D(&input) = GST_VIDEO_INFO_FPS_D(&output);
  const FrameRect& content = frame.content;
  const std::unique_ptr<GstVideoConverter, ConverterFree> converter(gst_video_converter_new(
      &input, &output,
      gst_structure_new("config", GST_VIDEO_CONVERTER_OPT_SRC_X, G_TYPE_INT,
                        static_cast<gint>(content.x), GST_VIDEO_CONVERTER_OPT_SRC_Y, G_TYPE_INT,
                        static_cast<gint>(content.y), GST_VIDEO_CONVERTER_OPT_SRC_WIDTH, G_TYPE_INT,
                        static_cast<gint>(content.width), GST_VIDEO_CONVERTER_OPT_SRC_HEIGHT,
                        G_TYPE_INT, static_cast<gint>(content.height),
                        GST_VIDEO_CONVERTER_OPT_RESAMPLER_METHOD, GST_TYPE_VIDEO_RESAMPLER_METHOD,
                        GST_VIDEO_RESAMPLER_METHOD_LINEAR, nullptr)));
  if (!converter) Fail("The captured pixel format is not supported.");

  BgraImage image{size.width, size.height, std::vector<uint8_t>(GST_VIDEO_INFO_SIZE(&output))};
  GstVideoFrame in;
  if (!gst_video_frame_map(&in, &input, frame.buffer.get(), GST_MAP_READ)) {
    Fail("The captured frame could not be read.");
  }
  const GstBufferPtr pixels(gst_buffer_new_wrapped_full(static_cast<GstMemoryFlags>(0),
                                                        image.pixels.data(), image.pixels.size(), 0,
                                                        image.pixels.size(), nullptr, nullptr));
  GstVideoFrame out;
  const bool mapped = gst_video_frame_map(&out, &output, pixels.get(), GST_MAP_WRITE);
  if (mapped) {
    gst_video_converter_frame(converter.get(), &in, &out);
    gst_video_frame_unmap(&out);
  }
  gst_video_frame_unmap(&in);
  if (!mapped) Fail("The image could not be written.");
  for (size_t i = 3; i < image.pixels.size(); i += 4) image.pixels[i] = 255;
  return image;
}

}  // namespace desktop_screen_recorder
