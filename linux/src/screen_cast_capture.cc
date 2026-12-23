#include "screen_cast_capture.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace desktop_screen_recorder {

namespace {

constexpr auto kFirstFrameTimeout = std::chrono::seconds(5);
// The stream can break a moment before the portal tells that the window was
// closed.
constexpr auto kClosedTimeout = std::chrono::milliseconds(500);

// A window comes in a frame of the size of the screen, and the crop of the
// buffer tells where it is.
FrameRect ContentOf(GstBuffer* buffer, const GstVideoInfo& info) {
  const auto width = static_cast<uint32_t>(GST_VIDEO_INFO_WIDTH(&info));
  const auto height = static_cast<uint32_t>(GST_VIDEO_INFO_HEIGHT(&info));
  const GstVideoCropMeta* crop = gst_buffer_get_video_crop_meta(buffer);
  if (!crop) return {0, 0, width, height};
  const uint32_t x = std::min<uint32_t>(crop->x, width);
  const uint32_t y = std::min<uint32_t>(crop->y, height);
  return {x, y, std::min<uint32_t>(crop->width, width - x),
          std::min<uint32_t>(crop->height, height - y)};
}

}  // namespace

ScreenCastCapture::ScreenCastCapture(std::unique_ptr<IScreenCastSession> session,
                                     const IStreamSource& source)
    : session_(std::move(session)) {
  EnsureGStreamerStarted();
  gst_video_info_init(&info_);
  const GstElementPtr stream = source.Create(*session_);
  const GstElementPtr sink = MakeGstElement("appsink", "gstreamer1.0-plugins-base",
                                            ErrorCode::kCaptureUnavailable);
  // Plain memory: frames in GPU memory cannot be read here.
  const GstCapsPtr caps(gst_caps_new_empty_simple("video/x-raw"));
  g_object_set(sink.get(), "caps", caps.get(), "sync", FALSE, "max-buffers", 1, "drop", TRUE,
               nullptr);
  GstAppSinkCallbacks callbacks{};
  callbacks.new_sample = OnSample;
  callbacks.eos = [](GstAppSink*, gpointer self) {
    static_cast<ScreenCastCapture*>(self)->OnClosed();
  };
  gst_app_sink_set_callbacks(GST_APP_SINK(sink.get()), &callbacks, this, nullptr);
  pipeline_ = std::make_unique<GstPipeline>(
      std::initializer_list<GstElement*>{stream.get(), sink.get()},
      [this](const RecorderError& error) { OnPipelineError(error); });

  std::optional<RecorderError> failure;
  try {
    pipeline_->Play();
    std::unique_lock lock(mutex_);
    changed_.wait_for(lock, kFirstFrameTimeout, [this] { return first_ || ended_; });
    if (first_) {
      const FrameRect content = ContentOf(gst_sample_get_buffer(first_.get()), info_);
      size_ = {content.width, content.height};
    } else {
      failure = error_.value_or(RecorderError{ErrorCode::kCaptureUnavailable,
                                              closed_ ? "The source was closed."
                                                      : "No frames were captured from the screen.",
                                              std::nullopt});
    }
  } catch (const RecorderErrorException& e) {
    failure = e.error();
  }
  if (failure) {
    pipeline_.reset();  // Before the members its threads use.
    failure->code = ErrorCode::kCaptureUnavailable;
    throw RecorderErrorException(*failure);
  }
  session_->SetClosedHandler([this] { OnClosed(); });
}

ScreenCastCapture::~ScreenCastCapture() {
  Stop();
  // Both call back into this object from their threads.
  pipeline_.reset();
  session_.reset();
}

void ScreenCastCapture::Start(FrameHandler on_frame, ErrorHandler on_error,
                              ClosedHandler on_closed) {
  std::lock_guard lock(mutex_);
  on_frame_ = std::move(on_frame);
  on_error_ = std::move(on_error);
  on_closed_ = std::move(on_closed);
  if (GstSamplePtr first = std::move(first_)) {
    GstBuffer* buffer = gst_sample_get_buffer(first.get());
    on_frame_({buffer, info_, ContentOf(buffer, info_)});
  }
  // It may have ended in the meantime.
  if (closed_) on_closed_();
  if (error_) on_error_(*error_);
}

void ScreenCastCapture::Stop() {
  {
    std::lock_guard lock(mutex_);
    ended_ = true;
    on_frame_ = nullptr;
    on_error_ = nullptr;
    on_closed_ = nullptr;
  }
  pipeline_->Stop();
}

GstFlowReturn ScreenCastCapture::OnSample(GstAppSink* sink, gpointer self) {
  GstSamplePtr sample(gst_app_sink_pull_sample(sink));
  if (!sample) return GST_FLOW_EOS;
  static_cast<ScreenCastCapture*>(self)->Deliver(std::move(sample));
  return GST_FLOW_OK;
}

void ScreenCastCapture::Deliver(GstSamplePtr sample) {
  GstBuffer* buffer = gst_sample_get_buffer(sample.get());
  GstCaps* caps = gst_sample_get_caps(sample.get());
  if (!buffer || !caps || gst_buffer_get_size(buffer) == 0 ||
      GST_BUFFER_FLAG_IS_SET(buffer, GST_BUFFER_FLAG_CORRUPTED)) {
    return;
  }
  std::lock_guard lock(mutex_);
  if (ended_) return;
  if (caps != caps_.get()) {
    GstVideoInfo info;
    if (!gst_video_info_from_caps(&info, caps)) return;
    info_ = info;
    caps_.reset(gst_caps_ref(caps));
  }
  const FrameRect content = ContentOf(buffer, info_);
  if (content.width < 2 || content.height < 2) return;  // E.g. a window that is being minimized.
  if (on_frame_) {
    on_frame_({buffer, info_, content});
  } else {
    first_ = std::move(sample);
    changed_.notify_all();
  }
}

void ScreenCastCapture::OnPipelineError(const RecorderError& error) {
  if (session_->WaitUntilClosed(kClosedTimeout)) return OnClosed();
  std::lock_guard lock(mutex_);
  if (ended_) return;
  ended_ = true;
  error_ = error;
  changed_.notify_all();
  if (on_error_) on_error_(error);
}

void ScreenCastCapture::OnClosed() {
  std::lock_guard lock(mutex_);
  if (ended_) return;
  ended_ = true;
  closed_ = true;
  changed_.notify_all();
  if (on_closed_) on_closed_();
}

}  // namespace desktop_screen_recorder
