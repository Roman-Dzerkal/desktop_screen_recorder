#include "gst_image_encoder.h"

#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/video/video.h>

#include <algorithm>
#include <string>

#include "gst_pipeline.h"

namespace desktop_screen_recorder {

namespace {

constexpr const char* kPluginsBase = "gstreamer1.0-plugins-base";
constexpr const char* kPluginsGood = "gstreamer1.0-plugins-good";
constexpr auto kTimeout = std::chrono::seconds(30);

// The pixels of |image| in |info|, a packed RGB or BGRx layout.
GstBufferPtr CopyPixels(const BgraImage& image, const GstVideoInfo& info) {
  GstBufferPtr buffer(gst_buffer_new_allocate(nullptr, GST_VIDEO_INFO_SIZE(&info), nullptr));
  GstMapInfo map;
  gst_buffer_map(buffer.get(), &map, GST_MAP_WRITE);
  if (GST_VIDEO_INFO_FORMAT(&info) == GST_VIDEO_FORMAT_BGRx) {
    std::copy(image.pixels.begin(), image.pixels.end(), map.data);
  } else {
    for (uint32_t y = 0; y < image.height; ++y) {
      const uint8_t* in = image.pixels.data() + size_t{y} * image.stride();
      uint8_t* out = map.data + size_t{y} * GST_VIDEO_INFO_PLANE_STRIDE(&info, 0);
      for (uint32_t x = 0; x < image.width; ++x, in += 4, out += 3) {
        out[0] = in[2];
        out[1] = in[1];
        out[2] = in[0];
      }
    }
  }
  gst_buffer_unmap(buffer.get(), &map);
  return buffer;
}

std::vector<uint8_t> Run(const BgraImage& image, GstVideoFormat format, GstElementPtr encoder) {
  GstVideoInfo info;
  gst_video_info_set_format(&info, format, image.width, image.height);
  GST_VIDEO_INFO_FPS_N(&info) = 1;
  const GstCapsPtr caps(gst_video_info_to_caps(&info));
  GstElementPtr source = MakeGstElement("appsrc", kPluginsBase, ErrorCode::kEncoderUnavailable);
  g_object_set(source.get(), "caps", caps.get(), "format", GST_FORMAT_TIME, "max-bytes",
               guint64{0}, nullptr);
  GstElementPtr sink = MakeGstElement("appsink", kPluginsBase, ErrorCode::kEncoderUnavailable);
  g_object_set(sink.get(), "sync", FALSE, nullptr);
  GstPipeline pipeline({source.get(), encoder.get(), sink.get()}, nullptr);
  pipeline.Play();
  GstBufferPtr pixels = CopyPixels(image, info);
  GST_BUFFER_PTS(pixels.get()) = 0;
  GST_BUFFER_DURATION(pixels.get()) = GST_SECOND;
  gst_app_src_push_buffer(GST_APP_SRC(source.get()), pixels.release());
  gst_app_src_end_of_stream(GST_APP_SRC(source.get()));

  // Returns null at once when the pipeline fails: it then stops the stream.
  std::vector<uint8_t> bytes;
  const GstClockTime timeout = std::chrono::nanoseconds(kTimeout).count();
  if (const GstSamplePtr sample{gst_app_sink_try_pull_sample(GST_APP_SINK(sink.get()), timeout)}) {
    GstBuffer* encoded = gst_sample_get_buffer(sample.get());
    bytes.resize(gst_buffer_get_size(encoded));
    gst_buffer_extract(encoded, 0, bytes.data(), bytes.size());
  }
  if (bytes.empty()) {
    const auto error = pipeline.error();
    throw RecorderErrorException(
        ErrorCode::kEncoderUnavailable,
        "Could not encode the image: " + (error ? error->message : std::string("no data.")));
  }
  return bytes;
}

}  // namespace

std::vector<uint8_t> PngImageEncoder::Encode(const BgraImage& image, uint32_t) const {
  EnsureGStreamerStarted();
  GstElementPtr encoder = MakeGstElement("pngenc", kPluginsGood, ErrorCode::kEncoderUnavailable);
  return Run(image, GST_VIDEO_FORMAT_RGB, std::move(encoder));
}

std::vector<uint8_t> JpegImageEncoder::Encode(const BgraImage& image, uint32_t quality) const {
  EnsureGStreamerStarted();
  GstElementPtr encoder = MakeGstElement("jpegenc", kPluginsGood, ErrorCode::kEncoderUnavailable);
  g_object_set(encoder.get(), "quality", static_cast<int>(std::clamp<uint32_t>(quality, 1, 100)),
               nullptr);
  return Run(image, GST_VIDEO_FORMAT_BGRx, std::move(encoder));
}

}  // namespace desktop_screen_recorder
