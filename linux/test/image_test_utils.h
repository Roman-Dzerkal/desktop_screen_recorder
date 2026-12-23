#ifndef DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_

#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/video/video.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/bgra_image.h"
#include "src/gst_pipeline.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

inline Rgb PixelOf(const BgraImage& image, uint32_t x, uint32_t y) {
  const uint8_t* pixel = image.pixels.data() + size_t{y} * image.stride() + size_t{x} * 4;
  return {pixel[2], pixel[1], pixel[0]};
}

inline std::vector<uint8_t> ReadBytes(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

inline bool StartsWith(const std::vector<uint8_t>& bytes, const std::vector<uint8_t>& start) {
  return bytes.size() >= start.size() && std::equal(start.begin(), start.end(), bytes.begin());
}
inline bool IsPng(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'});
}
inline bool IsJpeg(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {0xFF, 0xD8, 0xFF});
}
inline bool IsWebp(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {'R', 'I', 'F', 'F'}) && bytes.size() > 12 && bytes[8] == 'W';
}

// Decodes an image file with a GStreamer element, e.g. "pngdec".
inline BgraImage DecodeImage(const std::vector<uint8_t>& bytes, const std::string& decoder) {
  EnsureGStreamerStarted();
  const std::string description = "appsrc name=in ! " + decoder +
                                  " ! videoconvert ! video/x-raw,format=BGRx ! "
                                  "appsink name=out sync=false";
  const GstElementPtr pipeline(
      GST_ELEMENT(gst_object_ref_sink(gst_parse_launch(description.c_str(), nullptr))));
  const GstElementPtr in(gst_bin_get_by_name(GST_BIN(pipeline.get()), "in"));
  const GstElementPtr out(gst_bin_get_by_name(GST_BIN(pipeline.get()), "out"));
  gst_element_set_state(pipeline.get(), GST_STATE_PLAYING);
  gst_app_src_push_buffer(GST_APP_SRC(in.get()),
                          gst_buffer_new_memdup(bytes.data(), bytes.size()));
  gst_app_src_end_of_stream(GST_APP_SRC(in.get()));
  const GstSamplePtr sample(
      gst_app_sink_try_pull_sample(GST_APP_SINK(out.get()), 10 * GST_SECOND));
  BgraImage image;
  if (sample) {
    GstVideoInfo info;
    gst_video_info_from_caps(&info, gst_sample_get_caps(sample.get()));
    image.width = static_cast<uint32_t>(GST_VIDEO_INFO_WIDTH(&info));
    image.height = static_cast<uint32_t>(GST_VIDEO_INFO_HEIGHT(&info));
    image.pixels.resize(GST_VIDEO_INFO_SIZE(&info));
    gst_buffer_extract(gst_sample_get_buffer(sample.get()), 0, image.pixels.data(),
                       image.pixels.size());
  }
  gst_element_set_state(pipeline.get(), GST_STATE_NULL);
  if (!sample) throw std::runtime_error("not an image");
  return image;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_
