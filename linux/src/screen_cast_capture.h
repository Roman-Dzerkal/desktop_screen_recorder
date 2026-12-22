#ifndef DESKTOP_SCREEN_RECORDER_SCREEN_CAST_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_SCREEN_CAST_CAPTURE_H_

#include <gst/app/gstappsink.h>

#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>

#include "capture_source.h"
#include "gst_pipeline.h"
#include "gst_ptr.h"
#include "screen_cast.h"
#include "stream_source.h"

namespace desktop_screen_recorder {

// Captures what the user has chosen in the dialog of the system. Frames come
// only when the picture changes.
//
// The size is known only from the first frame, so the stream runs from the
// constructor on.
class ScreenCastCapture final : public ICaptureSource {
 public:
  // Waits for the first frame. Throws RecorderErrorException.
  ScreenCastCapture(std::unique_ptr<IScreenCastSession> session, const IStreamSource& source);
  ~ScreenCastCapture() override;

  ScreenCastCapture(const ScreenCastCapture&) = delete;
  ScreenCastCapture& operator=(const ScreenCastCapture&) = delete;

  VideoSize size() const override { return size_; }
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

 private:
  static GstFlowReturn OnSample(GstAppSink* sink, gpointer self);
  void Deliver(GstSamplePtr sample);
  void OnPipelineError(const RecorderError& error);
  void OnClosed();

  std::unique_ptr<IScreenCastSession> session_;
  VideoSize size_{};

  // Handlers are called with it held, so Stop() waits for them.
  std::mutex mutex_;
  std::condition_variable changed_;
  FrameHandler on_frame_;
  ErrorHandler on_error_;
  ClosedHandler on_closed_;
  bool ended_ = false;  // Closed, failed or stopped: no more frames.
  bool closed_ = false;
  std::optional<RecorderError> error_;
  GstSamplePtr first_;  // The newest frame until Start().
  // Layout of the frames, updated when |caps_| change.
  GstCapsPtr caps_;
  GstVideoInfo info_;

  std::unique_ptr<GstPipeline> pipeline_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREEN_CAST_CAPTURE_H_
