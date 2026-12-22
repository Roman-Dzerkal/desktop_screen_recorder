#ifndef DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
#define DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_

#include <flutter_linux/flutter_linux.h>

#include <functional>
#include <memory>
#include <optional>
#include <string_view>

#include "backend.h"
#include "event_sink.h"
#include "recorder_controller.h"
#include "ui_dispatcher.h"

namespace desktop_screen_recorder {

// Handles the calls of the method channel: forwards them to the
// RecorderController and the providers, and sends replies and events back on
// the UI thread. Used on the UI thread only.
class ChannelHandler {
 public:
  // Called exactly once per call, on the UI thread, unless the handler is
  // destroyed first.
  using Reply = std::function<void(FlMethodResponse* response)>;

  ChannelHandler(std::unique_ptr<IUiDispatcher> dispatcher, std::unique_ptr<IEventSink> events,
                 Backend backend);

  // Closes an open system dialog, stops an active recording and waits for it.
  ~ChannelHandler();

  // |arguments| may be null.
  void HandleMethodCall(std::string_view method, FlValue* arguments, Reply reply);

 private:
  void StartRecording(FlValue* arguments, Reply reply);
  void StopRecording(Reply reply);
  void TakeScreenshot(FlValue* arguments, Reply reply);
  void OnStateChanged(RecordingState state, const RecorderError* async_error);
  void OnRecordingFinished(const RecordingResult& result);

  std::unique_ptr<IUiDispatcher> dispatcher_;
  std::unique_ptr<IEventSink> events_;
  // |screenshots| is used only on the controller's session thread.
  const Backend backend_;
  // Last: destroyed first, so no controller callback outlives the members
  // above.
  std::unique_ptr<RecorderController> controller_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
