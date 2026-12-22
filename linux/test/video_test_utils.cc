#include "test/video_test_utils.h"

#include <gst/app/gstappsink.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "src/gst_pipeline.h"

namespace desktop_screen_recorder {
namespace test {

bool Near(Rgb actual, Rgb expected, int tolerance) {
  return std::abs(actual.r - expected.r) <= tolerance &&
         std::abs(actual.g - expected.g) <= tolerance &&
         std::abs(actual.b - expected.b) <= tolerance;
}

Rgb YuvPicture::At(uint32_t x, uint32_t y) const {
  const double l = (luma.at(y * width + x) - 16) / 219.0;
  const uint32_t chroma = (y / 2) * ((width + 1) / 2) + x / 2;
  const double pb = (cb.at(chroma) - 128) / 224.0;
  const double pr = (cr.at(chroma) - 128) / 224.0;
  const auto to_byte = [](double value) {
    return static_cast<int>(std::lround(std::clamp(value, 0.0, 1.0) * 255));
  };
  return {to_byte(l + 1.5748 * pr), to_byte(l - 0.1873 * pb - 0.4681 * pr),
          to_byte(l + 1.8556 * pb)};
}

YuvPicture ReadPicture(GstBuffer* buffer, const GstVideoInfo& info) {
  GstVideoInfo layout = info;
  GstVideoFrame frame;
  if (!gst_video_frame_map(&frame, &layout, buffer, GST_MAP_READ)) {
    throw std::runtime_error("cannot map the frame");
  }
  YuvPicture picture;
  picture.width = GST_VIDEO_FRAME_WIDTH(&frame);
  picture.height = GST_VIDEO_FRAME_HEIGHT(&frame);
  std::vector<uint8_t>* const planes[] = {&picture.luma, &picture.cb, &picture.cr};
  for (int i = 0; i < 3; ++i) {
    const auto* data = static_cast<const uint8_t*>(GST_VIDEO_FRAME_COMP_DATA(&frame, i));
    for (int y = 0; y < GST_VIDEO_FRAME_COMP_HEIGHT(&frame, i); ++y) {
      const uint8_t* row = data + y * GST_VIDEO_FRAME_COMP_STRIDE(&frame, i);
      planes[i]->insert(planes[i]->end(), row, row + GST_VIDEO_FRAME_COMP_WIDTH(&frame, i));
    }
  }
  gst_video_frame_unmap(&frame);
  return picture;
}

DecodedVideo DecodeMp4(const std::string& path) {
  EnsureGStreamerStarted();
  GError* error = nullptr;
  const GstElementPtr pipeline(GST_ELEMENT(gst_object_ref_sink(gst_parse_launch(
      "filesrc name=file ! qtdemux ! h264parse name=parser ! openh264dec ! "
      "video/x-raw,format=I420 ! appsink name=sink sync=false",
      &error))));
  if (error) throw std::runtime_error(error->message);
  const GstElementPtr file(gst_bin_get_by_name(GST_BIN(pipeline.get()), "file"));
  const GstElementPtr sink(gst_bin_get_by_name(GST_BIN(pipeline.get()), "sink"));
  g_object_set(file.get(), "location", path.c_str(), nullptr);
  gst_element_set_state(pipeline.get(), GST_STATE_PLAYING);

  DecodedVideo video;
  while (const GstSamplePtr sample{
      gst_app_sink_try_pull_sample(GST_APP_SINK(sink.get()), 5 * GST_SECOND)}) {
    GstVideoInfo info;
    gst_video_info_from_caps(&info, gst_sample_get_caps(sample.get()));
    GstBuffer* buffer = gst_sample_get_buffer(sample.get());
    video.width = GST_VIDEO_INFO_WIDTH(&info);
    video.height = GST_VIDEO_INFO_HEIGHT(&info);
    const double start = static_cast<double>(GST_BUFFER_PTS(buffer)) / GST_SECOND;
    video.seconds = start + static_cast<double>(GST_BUFFER_DURATION(buffer)) / GST_SECOND;
    video.frames.push_back({start, ReadPicture(buffer, info)});
  }
  if (!video.frames.empty()) {
    const GstElementPtr parser(gst_bin_get_by_name(GST_BIN(pipeline.get()), "parser"));
    GstPad* pad = gst_element_get_static_pad(parser.get(), "sink");
    const GstCapsPtr caps(gst_pad_get_current_caps(pad));
    gst_object_unref(pad);
    if (caps) video.codec = gst_structure_get_name(gst_caps_get_structure(caps.get(), 0));
  }
  const bool complete = gst_app_sink_is_eos(GST_APP_SINK(sink.get()));
  gst_element_set_state(pipeline.get(), GST_STATE_NULL);
  if (!complete || video.frames.empty()) throw std::runtime_error("cannot decode " + path);
  return video;
}

size_t CountMp4Frames(const std::string& path) {
  EnsureGStreamerStarted();
  const GstElementPtr pipeline(GST_ELEMENT(gst_object_ref_sink(gst_parse_launch(
      "filesrc name=file ! qtdemux ! h264parse ! video/x-h264,alignment=au ! "
      "appsink name=sink sync=false",
      nullptr))));
  const GstElementPtr file(gst_bin_get_by_name(GST_BIN(pipeline.get()), "file"));
  const GstElementPtr sink(gst_bin_get_by_name(GST_BIN(pipeline.get()), "sink"));
  g_object_set(file.get(), "location", path.c_str(), nullptr);
  gst_element_set_state(pipeline.get(), GST_STATE_PLAYING);
  size_t count = 0;
  while (const GstSamplePtr sample{
      gst_app_sink_try_pull_sample(GST_APP_SINK(sink.get()), 5 * GST_SECOND)}) {
    ++count;
  }
  gst_element_set_state(pipeline.get(), GST_STATE_NULL);
  return count;
}

TestFrame::TestFrame(uint32_t width, uint32_t height, Rgb color) {
  EnsureGStreamerStarted();
  gst_video_info_set_format(&info, GST_VIDEO_FORMAT_BGRx, width, height);
  buffer.reset(gst_buffer_new_allocate(nullptr, GST_VIDEO_INFO_SIZE(&info), nullptr));
  Fill({0, 0, width, height}, color);
}

void TestFrame::Fill(FrameRect rect, Rgb color) {
  GstMapInfo map;
  gst_buffer_map(buffer.get(), &map, GST_MAP_WRITE);
  for (uint32_t y = rect.y; y < rect.y + rect.height; ++y) {
    for (uint32_t x = rect.x; x < rect.x + rect.width; ++x) {
      uint8_t* pixel = map.data + (size_t{y} * GST_VIDEO_INFO_WIDTH(&info) + x) * 4;
      pixel[0] = static_cast<uint8_t>(color.b);
      pixel[1] = static_cast<uint8_t>(color.g);
      pixel[2] = static_cast<uint8_t>(color.r);
      pixel[3] = 0;
    }
  }
  gst_buffer_unmap(buffer.get(), &map);
}

CapturedFrame TestFrame::frame() const {
  return {buffer.get(), info,
          {0, 0, static_cast<uint32_t>(GST_VIDEO_INFO_WIDTH(&info)),
           static_cast<uint32_t>(GST_VIDEO_INFO_HEIGHT(&info))}};
}

}  // namespace test
}  // namespace desktop_screen_recorder
