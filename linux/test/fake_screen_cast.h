#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREEN_CAST_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREEN_CAST_H_

#include <gst/app/gstappsrc.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "src/gst_pipeline.h"
#include "src/restore_token_store.h"
#include "src/screen_cast.h"
#include "src/stream_source.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

// A session whose stream comes from the test. Outlives the objects below.
class FakeScreenCast {
 public:
  FakeScreenCast() { EnsureGStreamerStarted(); }

  // The user closes the window.
  void Close() {
    IScreenCastSession::ClosedHandler handler;
    {
      std::lock_guard lock(mutex);
      closed = true;
      handler = on_closed;
      changed.notify_all();
    }
    if (handler) handler();
  }

  static GstBufferPtr WithCrop(const TestFrame& frame, std::optional<FrameRect> crop) {
    GstBufferPtr buffer(gst_buffer_copy(frame.buffer.get()));
    if (crop) {
      GstVideoCropMeta* meta = gst_buffer_add_video_crop_meta(buffer.get());
      meta->x = crop->x;
      meta->y = crop->y;
      meta->width = crop->width;
      meta->height = crop->height;
    }
    return buffer;
  }

  // Sends a frame. |crop| is where the window is in it.
  void Push(const TestFrame& frame, std::optional<FrameRect> crop = std::nullopt) {
    const GstCapsPtr caps(gst_video_info_to_caps(&frame.info));
    gst_app_src_set_caps(GST_APP_SRC(source.get()), caps.get());
    gst_app_src_push_buffer(GST_APP_SRC(source.get()), WithCrop(frame, crop).release());
  }

  void Break() {
    GST_ELEMENT_ERROR(source.get(), RESOURCE, READ, ("The stream broke."), (nullptr));
  }

  // Sent as soon as the stream runs; none if empty.
  std::optional<TestFrame> first_frame = TestFrame(64, 48, {255, 255, 255});
  std::optional<FrameRect> first_crop;
  std::optional<RecorderError> open_error;
  std::optional<RecorderError> stream_error;  // Of EnsureAvailable().
  std::string restore_token;                  // Of the next session.
  std::vector<ScreenCastRequest> requests;
  int sessions = 0;  // Open ones.

  std::mutex mutex;
  std::condition_variable changed;
  bool closed = false;
  IScreenCastSession::ClosedHandler on_closed;
  GstElementPtr source;
};

class FakeScreenCastSession final : public IScreenCastSession {
 public:
  explicit FakeScreenCastSession(FakeScreenCast* cast)
      : cast_(cast), token_(cast->restore_token) {
    ++cast_->sessions;
  }
  ~FakeScreenCastSession() override {
    std::lock_guard lock(cast_->mutex);
    cast_->on_closed = nullptr;
    --cast_->sessions;
  }
  int pipewire_fd() const override { return -1; }
  uint32_t node_id() const override { return 1; }
  std::string restore_token() const override { return token_; }
  void SetClosedHandler(ClosedHandler handler) override {
    {
      std::lock_guard lock(cast_->mutex);
      cast_->on_closed = handler;
      if (!cast_->closed) return;
    }
    handler();
  }
  bool WaitUntilClosed(std::chrono::milliseconds timeout) override {
    std::unique_lock lock(cast_->mutex);
    return cast_->changed.wait_for(lock, timeout, [this] { return cast_->closed; });
  }

 private:
  FakeScreenCast* cast_;
  const std::string token_;
};

class FakeScreenCastPortal final : public IScreenCastPortal {
 public:
  explicit FakeScreenCastPortal(FakeScreenCast* cast) : cast_(cast) {}
  std::unique_ptr<IScreenCastSession> Open(const ScreenCastRequest& request) override {
    cast_->requests.push_back(request);
    if (cast_->open_error) throw RecorderErrorException(*cast_->open_error);
    return std::make_unique<FakeScreenCastSession>(cast_);
  }
  void Cancel() override {}

 private:
  FakeScreenCast* cast_;
};

class FakeStreamSource final : public IStreamSource {
 public:
  explicit FakeStreamSource(FakeScreenCast* cast) : cast_(cast) {}
  void EnsureAvailable() const override {
    if (cast_->stream_error) throw RecorderErrorException(*cast_->stream_error);
  }
  GstElementPtr Create(const IScreenCastSession&) const override {
    GstElementPtr source =
        MakeGstElement("appsrc", "gstreamer1.0-plugins-base", ErrorCode::kCaptureUnavailable);
    g_object_set(source.get(), "is-live", TRUE, "format", GST_FORMAT_TIME, nullptr);
    cast_->source.reset(GST_ELEMENT(gst_object_ref(source.get())));
    g_signal_connect(source.get(), "need-data", G_CALLBACK(OnNeedData), cast_);
    return source;
  }

 private:
  static void OnNeedData(GstElement*, guint, gpointer data) {
    auto* cast = static_cast<FakeScreenCast*>(data);
    if (!cast->first_frame) return;
    const TestFrame frame = std::move(*std::exchange(cast->first_frame, std::nullopt));
    cast->Push(frame, cast->first_crop);
  }

  FakeScreenCast* cast_;
};

class FakeTokenStore final : public IRestoreTokenStore {
 public:
  std::string Load() const override { return token; }
  void Save(const std::string& value) override {
    token = value;
    ++saved;
  }
  std::string token;
  int saved = 0;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREEN_CAST_H_
