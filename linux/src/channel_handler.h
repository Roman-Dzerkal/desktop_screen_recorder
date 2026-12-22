#ifndef DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
#define DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_

#include <flutter_linux/flutter_linux.h>

#include <functional>
#include <memory>
#include <optional>
#include <string_view>

#include "audio_device_provider.h"
#include "event_sink.h"
#include "monitor_provider.h"
#include "recorder_controller.h"
#include "screenshot.h"
#include "ui_dispatcher.h"
#include "window_provider.h"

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
                 std::shared_ptr<const IMonitorProvider> monitors,
                 std::shared_ptr<const IWindowProvider> windows,
                 std::shared_ptr<const IAudioDeviceProvider> audio_devices,
                 std::shared_ptr<IScreenshotTaker> screenshots,
                 RecorderController::SessionFactory session_factory);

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
  std::shared_ptr<const IMonitorProvider> monitors_;
  std::shared_ptr<const IWindowProvider> windows_;
  std::shared_ptr<const IAudioDeviceProvider> audio_devices_;
  // Used only on the controller's session thread.
  std::shared_ptr<IScreenshotTaker> screenshots_;
  // Last: destroyed first, so no controller callback outlives the members
  // above.
  std::unique_ptr<RecorderController> controller_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CHANNEL_HANDLER_H_
