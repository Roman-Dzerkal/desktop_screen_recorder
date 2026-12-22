#ifndef DESKTOP_SCREEN_RECORDER_GST_PIPELINE_H_
#define DESKTOP_SCREEN_RECORDER_GST_PIPELINE_H_

#include <gst/gst.h>

#include <chrono>
#include <condition_variable>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <optional>

#include "gst_ptr.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

// Starts GStreamer once per process. Throws
// RecorderErrorException(kRecordingFailed).
void EnsureGStreamerStarted();

// Creates an element of the plugin in the distribution package |package|.
// If it is not installed, throws |missing| with a message naming both.
GstElementPtr MakeGstElement(const char* factory, const char* package, ErrorCode missing);

// A running GStreamer pipeline. Watches the bus without a main loop.
class GstPipeline {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;

  // Links |elements| in order. |on_error| gets the first error, on a streaming
  // thread; it must not call back into this object. May be null.
  GstPipeline(std::initializer_list<GstElement*> elements, ErrorHandler on_error);
  ~GstPipeline();  // Stops.

  GstPipeline(const GstPipeline&) = delete;
  GstPipeline& operator=(const GstPipeline&) = delete;

  // Throws RecorderErrorException(kRecordingFailed).
  void Play();

  // Stops all streaming threads; no handler is called after it returns.
  // Idempotent.
  void Stop();

  // The first error, if any.
  std::optional<RecorderError> error() const;

  // Waits for the end of the stream or an error. Returns false on timeout.
  bool WaitForEnd(std::chrono::milliseconds timeout);

 private:
  static GstBusSyncReply OnMessage(GstBus* bus, GstMessage* message, gpointer self);

  GstElementPtr pipeline_;
  const ErrorHandler on_error_;
  mutable std::mutex mutex_;
  std::condition_variable ended_;
  std::optional<RecorderError> error_;
  bool end_of_stream_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_GST_PIPELINE_H_
