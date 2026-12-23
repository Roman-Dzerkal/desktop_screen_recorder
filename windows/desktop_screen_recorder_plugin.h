#ifndef FLUTTER_PLUGIN_DESKTOP_SCREEN_RECORDER_PLUGIN_H_
#define FLUTTER_PLUGIN_DESKTOP_SCREEN_RECORDER_PLUGIN_H_

#include <flutter/encodable_value.h>
#include <flutter/event_channel.h>
#include <flutter/event_sink.h>
#include <flutter/method_channel.h>
#include <flutter/plugin_registrar_windows.h>

#include <memory>

#include "src/audio_device_provider.h"
#include "src/monitor_provider.h"
#include "src/window_provider.h"
#include "src/recorder_controller.h"
#include "src/screenshot.h"
#include "src/ui_dispatcher.h"

namespace desktop_screen_recorder {

// Flutter channel layer: decodes method calls, forwards them to the
// RecorderController and sends replies and state events back to Dart on the
// UI thread, including a result event for every finalized recording. See
// the channel contract in CLAUDE.md.
class DesktopScreenRecorderPlugin : public flutter::Plugin {
 public:
  static void RegisterWithRegistrar(flutter::PluginRegistrarWindows* registrar);

  DesktopScreenRecorderPlugin(std::unique_ptr<IUiDispatcher> dispatcher,
                              std::shared_ptr<const IMonitorProvider> monitors,
                              std::shared_ptr<const IWindowProvider> windows,
                              std::shared_ptr<const IAudioDeviceProvider> audio_devices,
                              std::shared_ptr<IScreenshotTaker> screenshots,
                              RecorderController::SessionFactory session_factory);

  ~DesktopScreenRecorderPlugin() override;

  // Disallow copy and assign.
  DesktopScreenRecorderPlugin(const DesktopScreenRecorderPlugin&) = delete;
  DesktopScreenRecorderPlugin& operator=(const DesktopScreenRecorderPlugin&) = delete;

  // Called when a method is called on this plugin's channel from Dart.
  void HandleMethodCall(
      const flutter::MethodCall<flutter::EncodableValue>& method_call,
      std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>> result);

  // Sets (or clears, with nullptr) the sink for state events. UI thread only.
  void SetEventSink(std::unique_ptr<flutter::EventSink<flutter::EncodableValue>> sink);

 private:
  using Result = std::shared_ptr<flutter::MethodResult<flutter::EncodableValue>>;

  void HandleGetCapabilities(Result result);
  void HandleGetMonitors(Result result);
  void HandleGetWindows(Result result);
  void HandleGetAudioDevices(Result result);
  void HandleStartRecording(const flutter::EncodableValue* arguments, Result result);
  void HandleStopRecording(Result result);
  // Replies with nothing, or with |error|.
  void ReplyDone(const std::optional<RecorderError>& error, Result result);
  void HandleTakeScreenshot(const flutter::EncodableValue* arguments, Result result);
  void OnStateChanged(RecordingState state, const RecorderError* async_error);
  void OnRecordingFinished(const RecordingResult& result);

  // Kept alive for the plugin's lifetime; null in unit tests.
  std::unique_ptr<flutter::MethodChannel<flutter::EncodableValue>> method_channel_;
  std::unique_ptr<flutter::EventChannel<flutter::EncodableValue>> state_channel_;

  std::unique_ptr<IUiDispatcher> dispatcher_;
  std::shared_ptr<const IMonitorProvider> monitors_;
  std::shared_ptr<const IWindowProvider> windows_;
  std::shared_ptr<const IAudioDeviceProvider> audio_devices_;
  // Used only on the controller's session thread.
  std::shared_ptr<IScreenshotTaker> screenshots_;
  std::unique_ptr<flutter::EventSink<flutter::EncodableValue>> event_sink_;
  // Last: destroyed first, so no controller callback outlives the members
  // above.
  std::unique_ptr<RecorderController> controller_;
};

}  // namespace desktop_screen_recorder

#endif  // FLUTTER_PLUGIN_DESKTOP_SCREEN_RECORDER_PLUGIN_H_
