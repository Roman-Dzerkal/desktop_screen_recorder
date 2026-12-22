#ifndef DESKTOP_SCREEN_RECORDER_GST_FRAME_CONVERTER_H_
#define DESKTOP_SCREEN_RECORDER_GST_FRAME_CONVERTER_H_

#include <gst/video/video.h>

#include <cstdint>
#include <memory>
#include <optional>

#include "frame_processor.h"
#include "gst_ptr.h"

namespace desktop_screen_recorder {

// Layout of the frames the encoder gets: I420, BT.709 studio range.
GstVideoInfo EncoderInputInfo(VideoSize size, uint32_t fps);

// Crops to the frame content, scales and converts on the CPU in one pass.
// Content of another shape than the output is letterboxed. A repeated frame
// is converted only once.
class GstFrameConverter final : public IFrameProcessor {
 public:
  // |output| is rounded down to even numbers.
  explicit GstFrameConverter(VideoSize output);
  ~GstFrameConverter() override;

  VideoSize output_size() const override { return output_; }
  GstBuffer* Process(const FrameSnapshot& frame) override;

 private:
  void Configure(const GstVideoInfo& info, const FrameRect& content);

  struct ConverterFree {
    void operator()(GstVideoConverter* converter) const { gst_video_converter_free(converter); }
  };

  const VideoSize output_;
  GstVideoInfo output_info_;
  GstBufferPoolPtr pool_;
  std::unique_ptr<GstVideoConverter, ConverterFree> converter_;
  GstVideoInfo input_info_;  // What |converter_| was made for.
  FrameRect content_{};
  GstBufferPtr converted_;
  std::optional<uint64_t> converted_sequence_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GST_FRAME_CONVERTER_H_
