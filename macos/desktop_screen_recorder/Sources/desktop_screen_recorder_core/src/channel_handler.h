#ifndef DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
#define DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_

#import <Foundation/Foundation.h>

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
// RecorderController, the providers and the permission check, and sends
// replies and events back on the UI thread. Used on the UI thread only.
class ChannelHandler {
 public:
  // Gets a value (nil for none), a DSRChannelError or
  // DSRMethodNotImplemented. Called exactly once per call, on the UI thread,
  // unless the handler is destroyed first.
  using Reply = std::function<void(id result)>;

  ChannelHandler(std::unique_ptr<IUiDispatcher> dispatcher, std::unique_ptr<IEventSink> events,
                 Backend backend);

  // Closes an open system dialog, stops an active recording and waits for it.
  ~ChannelHandler();

  // |arguments| may be nil.
  void HandleMethodCall(std::string_view method, id arguments, Reply reply);

 private:
  void StartRecording(id arguments, Reply reply);
  void StopRecording(Reply reply);
  void TakeScreenshot(id arguments, Reply reply);
  // Replies with the answer of the permission check.
  IScreenCaptureAccess::Callback ReplyWithPermission(Reply reply);
  // Runs |task| on the UI thread unless the handler is gone by then.
  void Post(std::function<void()> task);
  void OnStateChanged(RecordingState state, const RecorderError* async_error);
  void OnRecordingFinished(const RecordingResult& result);

  // Shared with permission checks, which may answer after the handler is
  // gone; |alive_| then drops their replies.
  std::shared_ptr<IUiDispatcher> dispatcher_;
  // Read and written on the UI thread only.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  std::unique_ptr<IEventSink> events_;
  // |screenshots| is used only on the controller's session thread.
  const Backend backend_;
  // Last: destroyed first, so no controller callback outlives the members
  // above.
  std::unique_ptr<RecorderController> controller_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
