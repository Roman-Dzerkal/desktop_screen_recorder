#ifndef DESKTOP_SCREEN_RECORDER_FL_EVENT_SINK_H_
#define DESKTOP_SCREEN_RECORDER_FL_EVENT_SINK_H_

#include <flutter_linux/flutter_linux.h>

#include "event_sink.h"

namespace desktop_screen_recorder {

// Sends events to Dart over a Flutter event channel. They are dropped while
// nobody listens.
class FlEventSink final : public IEventSink {
 public:
  FlEventSink(FlBinaryMessenger* messenger, const char* channel_name);
  ~FlEventSink() override;

  FlEventSink(const FlEventSink&) = delete;
  FlEventSink& operator=(const FlEventSink&) = delete;

  void Send(FlValue* event) override;
  void SendError(const RecorderError& error) override;

 private:
  static FlMethodErrorResponse* OnListen(FlEventChannel*, FlValue*, gpointer self);
  static FlMethodErrorResponse* OnCancel(FlEventChannel*, FlValue*, gpointer self);

  FlEventChannel* channel_;
  bool listening_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_FL_EVENT_SINK_H_
