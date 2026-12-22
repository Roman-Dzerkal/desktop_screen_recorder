#include "openh264_encoder.h"

#include <chrono>
#include <string>

#include "gst_frame_converter.h"
#include "output_file.h"

namespace desktop_screen_recorder {

namespace {

using namespace std::chrono_literals;

constexpr const char* kCore = "libgstreamer1.0-0";
constexpr const char* kPluginsBase = "gstreamer1.0-plugins-base";
constexpr const char* kPluginsGood = "gstreamer1.0-plugins-good";
constexpr const char* kPluginsBad = "gstreamer1.0-plugins-bad";

// Frames waiting for the encoder. Few: they are what a stop has to wait for.
constexpr uint64_t kMaxQueuedFrames = 3;
constexpr auto kFinalizeTimeout = 60s;

// H.264 level 5.2, the highest one OpenH264 supports: macroblocks of 16x16.
constexpr uint32_t kMaxMacroblocks = 36864;
constexpr uint32_t kMinSide = 16;

constexpr GstClockTime ToGst(int64_t hns) { return static_cast<GstClockTime>(hns) * 100; }

void CheckSize(VideoSize size) {
  const uint64_t macroblocks =
      uint64_t{(size.width + 15) / 16} * uint64_t{(size.height + 15) / 16};
  if (size.width >= kMinSide && size.height >= kMinSide && macroblocks <= kMaxMacroblocks) return;
  throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                               "OpenH264 cannot encode a video of " + std::to_string(size.width) +
                                   "x" + std::to_string(size.height) +
                                   " pixels. Limit the resolution of large screens, e.g. to "
                                   "p2160.");
}

GstElementPtr MakeSource(VideoSize size, uint32_t fps) {
  GstElementPtr source = MakeGstElement("appsrc", kPluginsBase, ErrorCode::kEncoderUnavailable);
  const GstVideoInfo info = EncoderInputInfo(size, fps);
  const GstCapsPtr caps(gst_video_info_to_caps(&info));
  g_object_set(source.get(), "caps", caps.get(), "format", GST_FORMAT_TIME, "block", TRUE,
               "max-buffers", static_cast<guint64>(kMaxQueuedFrames), "max-bytes",
               static_cast<guint64>(0), nullptr);
  return source;
}

GstElementPtr MakeEncoder(uint32_t bitrate, uint32_t fps) {
  GstElementPtr encoder =
      MakeGstElement("openh264enc", kPluginsBad, ErrorCode::kEncoderUnavailable);
  gst_util_set_object_arg(G_OBJECT(encoder.get()), "rate-control", "bitrate");
  gst_util_set_object_arg(G_OBJECT(encoder.get()), "usage-type", "camera");
  gst_util_set_object_arg(G_OBJECT(encoder.get()), "complexity", "medium");
  g_object_set(encoder.get(), "bitrate", bitrate, "gop-size", 2 * fps, nullptr);
  return encoder;
}

void EndStream(GstElement* source) { gst_app_src_end_of_stream(GST_APP_SRC(source)); }

// Encodes one small frame. The element can be there without a working codec:
// Fedora installs a stub of OpenH264 by default.
void EncodeTestFrame() {
  constexpr VideoSize kSize{64, 64};
  GstElementPtr source = MakeSource(kSize, 30);
  GstElementPtr encoder = MakeEncoder(1'000'000, 30);
  GstElementPtr sink = MakeGstElement("fakesink", kCore, ErrorCode::kEncoderUnavailable);
  g_object_set(sink.get(), "async", FALSE, nullptr);
  GstPipeline pipeline({source.get(), encoder.get(), sink.get()}, nullptr);
  pipeline.Play();
  const GstVideoInfo info = EncoderInputInfo(kSize, 30);
  GstBuffer* frame = gst_buffer_new_allocate(nullptr, GST_VIDEO_INFO_SIZE(&info), nullptr);
  gst_buffer_memset(frame, 0, 128, GST_VIDEO_INFO_SIZE(&info));
  GST_BUFFER_PTS(frame) = 0;
  gst_app_src_push_buffer(GST_APP_SRC(source.get()), frame);
  EndStream(source.get());
  const bool ended = pipeline.WaitForEnd(5s);
  if (ended && !pipeline.error()) return;
  throw RecorderErrorException(
      ErrorCode::kEncoderUnavailable,
      "OpenH264 does not work: " +
          (ended ? pipeline.error()->message : std::string("no answer from the encoder.")) +
          " Install the real codec (Debian and Ubuntu: libopenh264; Fedora: openh264 from the "
          "fedora-cisco-openh264 repository).");
}

void CheckEncoderOnce() {
  static const bool works = (EncodeTestFrame(), true);  // Retried if it throws.
  static_cast<void>(works);
}

}  // namespace

OpenH264Encoder::~OpenH264Encoder() = default;

void OpenH264Encoder::Open(const VideoEncoderConfig& config) {
  EnsureGStreamerStarted();
  CheckSize(config.size);
  CheckEncoderOnce();

  source_ = MakeSource(config.size, config.fps);
  GstElementPtr encoder = MakeEncoder(config.bitrate, config.fps);
  GstElementPtr parser = MakeGstElement("h264parse", kPluginsBad, ErrorCode::kEncoderUnavailable);
  GstElementPtr muxer = MakeGstElement("mp4mux", kPluginsGood, ErrorCode::kEncoderUnavailable);
  GstElementPtr sink = MakeGstElement("filesink", kCore, ErrorCode::kEncoderUnavailable);
  g_object_set(sink.get(), "location", config.output_path.c_str(), "sync", FALSE, "async", FALSE,
               nullptr);

  CreateOutputFile(config.output_path);
  // After an error nobody takes frames from the source any more: ending the
  // stream wakes up a WriteFrame() that waits for space.
  pipeline_ = std::make_unique<GstPipeline>(
      std::initializer_list<GstElement*>{source_.get(), encoder.get(), parser.get(), muxer.get(),
                                         sink.get()},
      [source = source_.get()](const RecorderError&) { EndStream(source); });
  pipeline_->Play();
}

void OpenH264Encoder::WriteFrame(GstBuffer* frame, int64_t timestamp_hns, int64_t duration_hns) {
  // Shares the pixels; only the times are its own.
  GstBuffer* timed = gst_buffer_copy(frame);
  GST_BUFFER_PTS(timed) = ToGst(timestamp_hns);
  GST_BUFFER_DTS(timed) = GST_CLOCK_TIME_NONE;
  GST_BUFFER_DURATION(timed) = ToGst(duration_hns);
  const GstFlowReturn flow = gst_app_src_push_buffer(GST_APP_SRC(source_.get()), timed);
  if (const auto error = pipeline_->error()) throw RecorderErrorException(*error);
  if (flow != GST_FLOW_OK) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 std::string("The encoder did not accept a frame: ") +
                                     gst_flow_get_name(flow) + ".");
  }
}

void OpenH264Encoder::Finalize() {
  EndStream(source_.get());
  const bool ended = pipeline_->WaitForEnd(kFinalizeTimeout);
  pipeline_->Stop();
  if (const auto error = pipeline_->error()) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed, error->message, error->hresult);
  }
  if (!ended) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                 "The video file was not completed in time.");
  }
}

}  // namespace desktop_screen_recorder
