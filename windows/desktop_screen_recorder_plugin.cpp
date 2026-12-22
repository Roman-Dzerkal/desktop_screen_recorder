#include "desktop_screen_recorder_plugin.h"

// This must be included before many other Windows headers.
#include <windows.h>

#include <flutter/event_channel.h>
#include <flutter/event_stream_handler_functions.h>
#include <flutter/standard_method_codec.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "src/capture_planner.h"
#include "src/error_from_exception.h"
#include "src/screenshot_service.h"
#include "src/wasapi_audio_device_provider.h"
#include "src/session_factory.h"
#include "src/wgc_frame_grabber.h"
#include "src/wic_image_encoder.h"
#include "src/win32_clipboard.h"
#include "src/string_utils.h"
#include "src/win32_monitor_provider.h"
#include "src/win32_window_provider.h"
#include "src/window_ui_dispatcher.h"

namespace desktop_screen_recorder {

namespace {

using flutter::EncodableMap;
using flutter::EncodableValue;

constexpr char kMethodChannel[] = "desktop_screen_recorder";
constexpr char kStateChannel[] = "desktop_screen_recorder/states";

EncodableValue ErrorDetails(const RecorderError& error) {
  if (!error.hresult) return EncodableValue();
  return EncodableValue(EncodableMap{
      {EncodableValue("hresult"), EncodableValue(static_cast<int32_t>(*error.hresult))},
  });
}

const EncodableValue* Find(const EncodableMap& map, const char* key) {
  auto it = map.find(EncodableValue(key));
  return it == map.end() ? nullptr : &it->second;
}

// |fallback| when the value is absent or not a bool.
bool AsBool(const EncodableValue* value, bool fallback) {
  const auto* v = value ? std::get_if<bool>(value) : nullptr;
  return v ? *v : fallback;
}

std::optional<int64_t> AsInteger(const EncodableValue* value) {
  if (!value) return std::nullopt;
  if (auto v = std::get_if<int32_t>(value)) return *v;
  if (auto v = std::get_if<int64_t>(value)) return *v;
  return std::nullopt;
}

// Decodes an optional monitor id: absent or null means the primary monitor.
std::variant<std::wstring, RecorderError> ParseMonitorId(const EncodableMap& source) {
  const EncodableValue* id_value = Find(source, "monitorId");
  if (!id_value || id_value->IsNull()) return std::wstring();
  const auto* id = std::get_if<std::string>(id_value);
  if (!id || id->empty()) {
    return RecorderError{ErrorCode::kMonitorNotFound,
                         "Invalid argument: monitorId must be a non-empty string or null.",
                         std::nullopt};
  }
  return Utf8ToWide(*id);
}

std::variant<CaptureTarget, RecorderError> ParseRegion(const EncodableMap& source) {
  auto monitor_id = ParseMonitorId(source);
  if (auto* error = std::get_if<RecorderError>(&monitor_id)) return *error;
  int64_t values[4];
  const char* keys[] = {"x", "y", "width", "height"};
  for (int i = 0; i < 4; ++i) {
    const std::optional<int64_t> value = AsInteger(Find(source, keys[i]));
    if (!value || *value < 0 || *value > UINT32_MAX) {
      return RecorderError{ErrorCode::kInvalidRegion,
                           std::string("Invalid argument: region ") + keys[i] +
                               " must be a non-negative integer.",
                           std::nullopt};
    }
    values[i] = *value;
  }
  return RegionTarget{std::move(std::get<std::wstring>(monitor_id)),
                      FrameRect{static_cast<uint32_t>(values[0]), static_cast<uint32_t>(values[1]),
                                static_cast<uint32_t>(values[2]),
                                static_cast<uint32_t>(values[3])}};
}

// The map Dart reads as RecordingResult.
EncodableValue ResultMap(const RecordingResult& recording) {
  return EncodableValue(EncodableMap{
      {EncodableValue("path"), EncodableValue(WideToUtf8(recording.path))},
      // 100 ns units -> microseconds.
      {EncodableValue("durationMicros"),
       EncodableValue(static_cast<int64_t>(recording.duration_hns / 10))},
      {EncodableValue("width"), EncodableValue(static_cast<int32_t>(recording.width))},
      {EncodableValue("height"), EncodableValue(static_cast<int32_t>(recording.height))},
      {EncodableValue("endReason"), EncodableValue(EndReasonName(recording.end_reason))},
      {EncodableValue("audioPath"), recording.audio_path
                                         ? EncodableValue(WideToUtf8(*recording.audio_path))
                                         : EncodableValue()},
      {EncodableValue("encoder"),
       EncodableValue(EncodableMap{
           {EncodableValue("hardware"), EncodableValue(recording.encoder.hardware)},
           {EncodableValue("name"), recording.encoder.name.empty()
                                        ? EncodableValue()
                                        : EncodableValue(WideToUtf8(recording.encoder.name))},
       })},
  });
}

std::variant<CaptureTarget, RecorderError> ParseWindow(const EncodableMap& source) {
  const std::optional<int64_t> id = AsInteger(Find(source, "windowId"));
  if (!id || *id == 0) {
    return RecorderError{ErrorCode::kWindowNotFound,
                         "Invalid argument: windowId must be a non-zero integer.", std::nullopt};
  }
  return WindowTarget{WindowHandle(*id)};
}

// Decodes the `source` argument. Absent or null means the primary monitor.
std::variant<CaptureTarget, RecorderError> ParseSource(const EncodableValue* value) {
  if (!value || value->IsNull()) return MonitorTarget{};
  const auto* source = std::get_if<EncodableMap>(value);
  const EncodableValue* type_value = source ? Find(*source, "type") : nullptr;
  const auto* type = type_value ? std::get_if<std::string>(type_value) : nullptr;
  if (!type) {
    return RecorderError{ErrorCode::kCaptureUnavailable,
                         "Invalid argument: source must be a map with a type.", std::nullopt};
  }
  if (*type == "monitor") {
    auto monitor_id = ParseMonitorId(*source);
    if (auto* error = std::get_if<RecorderError>(&monitor_id)) return *error;
    return MonitorTarget{std::move(std::get<std::wstring>(monitor_id))};
  }
  if (*type == "window") return ParseWindow(*source);
  if (*type == "region") return ParseRegion(*source);
  if (*type == "systemPicker") {
    const EncodableValue* reuse = Find(*source, "reuseSelection");
    const bool* reuse_value = reuse ? std::get_if<bool>(reuse) : nullptr;
    return SystemPickerTarget{reuse_value && *reuse_value};
  }
  return RecorderError{ErrorCode::kCaptureUnavailable,
                       "Unknown capture source type \"" + *type + "\".", std::nullopt};
}

// Decodes the `audio` argument of startRecording. Absent or null means no
// audio track.
std::variant<std::optional<AudioCaptureOptions>, RecorderError> ParseAudio(
    const EncodableValue* value) {
  if (!value || value->IsNull()) return std::optional<AudioCaptureOptions>();
  const auto* map = std::get_if<EncodableMap>(value);
  if (!map) {
    return RecorderError{ErrorCode::kAudioUnavailable, "Invalid argument: audio must be a map.",
                         std::nullopt};
  }
  AudioCaptureOptions options;
  if (const EncodableValue* path = Find(*map, "separateAudioPath"); path && !path->IsNull()) {
    const auto* text = std::get_if<std::string>(path);
    if (!text || text->empty()) {
      return RecorderError{ErrorCode::kInvalidOutputPath,
                           "Invalid argument: separateAudioPath must be a non-empty string or null.",
                           std::nullopt};
    }
    options.separate_audio_path = Utf8ToWide(*text);
  }
  options.system_audio = AsBool(Find(*map, "systemAudio"), false);
  if (const EncodableValue* microphone = Find(*map, "microphone");
      microphone && !microphone->IsNull()) {
    const auto* mic = std::get_if<EncodableMap>(microphone);
    const EncodableValue* id_value = mic ? Find(*mic, "deviceId") : nullptr;
    if (!mic) {
      return RecorderError{ErrorCode::kAudioDeviceNotFound,
                           "Invalid argument: microphone must be a map.", std::nullopt};
    }
    MicrophoneOptions microphone_options;
    if (id_value && !id_value->IsNull()) {
      const auto* id = std::get_if<std::string>(id_value);
      if (!id || id->empty()) {
        return RecorderError{ErrorCode::kAudioDeviceNotFound,
                             "Invalid argument: deviceId must be a non-empty string or null.",
                             std::nullopt};
      }
      microphone_options.device_id = Utf8ToWide(*id);
    }
    options.microphone = std::move(microphone_options);
  }
  if (!options.system_audio && !options.microphone) {
    return RecorderError{ErrorCode::kAudioUnavailable, "No audio source was selected.",
                         std::nullopt};
  }
  return std::optional<AudioCaptureOptions>(options);
}

// Decodes the `destination` argument of takeScreenshot.
std::variant<ScreenshotDestination, RecorderError> ParseDestination(const EncodableValue* value) {
  const auto* map = value ? std::get_if<EncodableMap>(value) : nullptr;
  const EncodableValue* type_value = map ? Find(*map, "type") : nullptr;
  const auto* type = type_value ? std::get_if<std::string>(type_value) : nullptr;
  if (type && *type == "clipboard") return ClipboardDestination{};
  if (type && *type == "file") {
    const EncodableValue* path_value = Find(*map, "path");
    const auto* path = path_value ? std::get_if<std::string>(path_value) : nullptr;
    if (path && !path->empty()) return FileDestination{Utf8ToWide(*path)};
  }
  return RecorderError{ErrorCode::kInvalidOutputPath,
                       "Invalid argument: destination must be a file with a path or the clipboard.",
                       std::nullopt};
}

// The map Dart reads as Screenshot.
EncodableValue ScreenshotMap(const ScreenshotResult& screenshot) {
  return EncodableValue(EncodableMap{
      {EncodableValue("path"),
       screenshot.path ? EncodableValue(WideToUtf8(*screenshot.path)) : EncodableValue()},
      {EncodableValue("width"), EncodableValue(static_cast<int32_t>(screenshot.width))},
      {EncodableValue("height"), EncodableValue(static_cast<int32_t>(screenshot.height))},
  });
}

}  // namespace

// static
void DesktopScreenRecorderPlugin::RegisterWithRegistrar(
    flutter::PluginRegistrarWindows* registrar) {
  auto monitors = std::make_shared<const Win32MonitorProvider>();
  // Recordings and screenshots share the D3D device and the capture items;
  // both run on the controller's session thread.
  auto planner = std::make_shared<CapturePlanner>(monitors);
  auto plugin = std::make_unique<DesktopScreenRecorderPlugin>(
      std::make_unique<WindowUiDispatcher>(registrar), monitors,
      std::make_shared<const Win32WindowProvider>(),
      std::make_shared<const WasapiAudioDeviceProvider>(),
      std::make_shared<ScreenshotService>(std::make_unique<WgcFrameGrabber>(planner),
                                          std::make_unique<Win32Clipboard>(WicImageEncoder::Png())),
      [factory = std::make_shared<WgcSessionFactory>(planner)](
          const RecordingOptions& options) { return factory->Create(options); });
  DesktopScreenRecorderPlugin* plugin_pointer = plugin.get();

  auto method_channel = std::make_unique<flutter::MethodChannel<EncodableValue>>(
      registrar->messenger(), kMethodChannel,
      &flutter::StandardMethodCodec::GetInstance());
  method_channel->SetMethodCallHandler(
      [plugin_pointer](const auto& call, auto result) {
        plugin_pointer->HandleMethodCall(call, std::move(result));
      });

  auto state_channel = std::make_unique<flutter::EventChannel<EncodableValue>>(
      registrar->messenger(), kStateChannel,
      &flutter::StandardMethodCodec::GetInstance());
  state_channel->SetStreamHandler(
      std::make_unique<flutter::StreamHandlerFunctions<EncodableValue>>(
          [plugin_pointer](const EncodableValue*,
                           std::unique_ptr<flutter::EventSink<EncodableValue>>&& sink)
              -> std::unique_ptr<flutter::StreamHandlerError<EncodableValue>> {
            plugin_pointer->SetEventSink(std::move(sink));
            return nullptr;
          },
          [plugin_pointer](const EncodableValue*)
              -> std::unique_ptr<flutter::StreamHandlerError<EncodableValue>> {
            plugin_pointer->SetEventSink(nullptr);
            return nullptr;
          }));

  plugin->method_channel_ = std::move(method_channel);
  plugin->state_channel_ = std::move(state_channel);
  registrar->AddPlugin(std::move(plugin));
}

DesktopScreenRecorderPlugin::DesktopScreenRecorderPlugin(
    std::unique_ptr<IUiDispatcher> dispatcher,
    std::shared_ptr<const IMonitorProvider> monitors,
    std::shared_ptr<const IWindowProvider> windows,
    std::shared_ptr<const IAudioDeviceProvider> audio_devices,
    std::shared_ptr<IScreenshotTaker> screenshots,
    RecorderController::SessionFactory session_factory)
    : dispatcher_(std::move(dispatcher)),
      monitors_(std::move(monitors)),
      windows_(std::move(windows)),
      audio_devices_(std::move(audio_devices)),
      screenshots_(std::move(screenshots)),
      controller_(std::make_unique<RecorderController>(
          std::move(session_factory),
          [this](RecordingState state, const RecorderError* async_error) {
            OnStateChanged(state, async_error);
          },
          [this](const RecordingResult& result) { OnRecordingFinished(result); })) {}

DesktopScreenRecorderPlugin::~DesktopScreenRecorderPlugin() = default;

void DesktopScreenRecorderPlugin::HandleMethodCall(
    const flutter::MethodCall<EncodableValue>& method_call,
    std::unique_ptr<flutter::MethodResult<EncodableValue>> result) {
  const std::string& method = method_call.method_name();
  Result shared_result = std::move(result);

  if (method == "getCapabilities") {
    HandleGetCapabilities(std::move(shared_result));
  } else if (method == "getMonitors") {
    HandleGetMonitors(std::move(shared_result));
  } else if (method == "getWindows") {
    HandleGetWindows(std::move(shared_result));
  } else if (method == "getAudioDevices") {
    HandleGetAudioDevices(std::move(shared_result));
  } else if (method == "startRecording") {
    HandleStartRecording(method_call.arguments(), std::move(shared_result));
  } else if (method == "stopRecording") {
    HandleStopRecording(std::move(shared_result));
  } else if (method == "pauseRecording") {
    ReplyDone(controller_->Pause(), std::move(shared_result));
  } else if (method == "resumeRecording") {
    ReplyDone(controller_->Resume(), std::move(shared_result));
  } else if (method == "takeScreenshot") {
    HandleTakeScreenshot(method_call.arguments(), std::move(shared_result));
  } else if (method == "getState") {
    shared_result->Success(EncodableValue(RecordingStateName(controller_->state())));
  } else {
    shared_result->NotImplemented();
  }
}

void DesktopScreenRecorderPlugin::HandleGetCapabilities(Result result) {
  result->Success(EncodableValue(EncodableMap{
      {EncodableValue("monitors"), EncodableValue(true)},
      {EncodableValue("windows"), EncodableValue(true)},
      {EncodableValue("regions"), EncodableValue(true)},
      {EncodableValue("systemPicker"), EncodableValue(false)},
      {EncodableValue("audio"), EncodableValue(true)},
      {EncodableValue("screenshots"), EncodableValue(true)},
      {EncodableValue("hardwareEncoder"), EncodableValue(true)},
  }));
}

void DesktopScreenRecorderPlugin::HandleGetMonitors(Result result) {
  flutter::EncodableList list;
  for (const MonitorInfo& monitor : monitors_->List()) {
    list.emplace_back(EncodableMap{
        {EncodableValue("id"), EncodableValue(WideToUtf8(monitor.id))},
        {EncodableValue("name"), EncodableValue(WideToUtf8(monitor.name))},
        {EncodableValue("x"), EncodableValue(monitor.x)},
        {EncodableValue("y"), EncodableValue(monitor.y)},
        {EncodableValue("width"), EncodableValue(static_cast<int32_t>(monitor.width))},
        {EncodableValue("height"), EncodableValue(static_cast<int32_t>(monitor.height))},
        {EncodableValue("isPrimary"), EncodableValue(monitor.is_primary)},
    });
  }
  result->Success(EncodableValue(std::move(list)));
}

void DesktopScreenRecorderPlugin::HandleGetWindows(Result result) {
  flutter::EncodableList list;
  for (const WindowInfo& window : windows_->List()) {
    list.push_back(EncodableMap{
        {EncodableValue("id"), EncodableValue(WindowId(window.handle))},
        {EncodableValue("title"), EncodableValue(WideToUtf8(window.title))},
        {EncodableValue("processName"), EncodableValue(WideToUtf8(window.process_name))},
        {EncodableValue("x"), EncodableValue(window.x)},
        {EncodableValue("y"), EncodableValue(window.y)},
        {EncodableValue("width"), EncodableValue(static_cast<int32_t>(window.width))},
        {EncodableValue("height"), EncodableValue(static_cast<int32_t>(window.height))},
        {EncodableValue("isMinimized"), EncodableValue(window.is_minimized)},
    });
  }
  result->Success(EncodableValue(std::move(list)));
}

void DesktopScreenRecorderPlugin::HandleGetAudioDevices(Result result) {
  flutter::EncodableList list;
  for (const AudioDeviceInfo& device : audio_devices_->List()) {
    list.push_back(EncodableMap{
        {EncodableValue("id"), EncodableValue(WideToUtf8(device.id))},
        {EncodableValue("name"), EncodableValue(WideToUtf8(device.name))},
        {EncodableValue("isDefault"), EncodableValue(device.is_default)},
    });
  }
  result->Success(EncodableValue(std::move(list)));
}

void DesktopScreenRecorderPlugin::HandleStartRecording(
    const EncodableValue* arguments, Result result) {
  const auto* map = arguments ? std::get_if<EncodableMap>(arguments) : nullptr;
  const EncodableValue* path_value = map ? Find(*map, "outputPath") : nullptr;
  const auto* path = path_value ? std::get_if<std::string>(path_value) : nullptr;
  const std::optional<int64_t> fps = map ? AsInteger(Find(*map, "fps")) : std::nullopt;

  if (!path) {
    result->Error(ErrorCodeName(ErrorCode::kInvalidOutputPath),
                  "Missing argument: outputPath.");
    return;
  }
  if (!fps || *fps <= 0 || *fps > 1000) {
    result->Error(ErrorCodeName(ErrorCode::kInvalidFps), "Missing or invalid argument: fps.");
    return;
  }
  // Absent means medium. An unknown name (from a newer Dart side) also falls
  // back to medium instead of failing the recording.
  const EncodableValue* quality_value = Find(*map, "quality");
  const auto* quality_name = quality_value ? std::get_if<std::string>(quality_value) : nullptr;
  const VideoQuality quality = quality_name
                                   ? ParseVideoQuality(*quality_name).value_or(VideoQuality::kMedium)
                                   : VideoQuality::kMedium;
  // Absent or unknown means the original size.
  const EncodableValue* resolution_value = Find(*map, "resolution");
  const auto* resolution_name =
      resolution_value ? std::get_if<std::string>(resolution_value) : nullptr;
  const VideoResolution resolution =
      resolution_name ? ParseVideoResolution(*resolution_name).value_or(VideoResolution::kOriginal)
                      : VideoResolution::kOriginal;
  std::variant<std::optional<AudioCaptureOptions>, RecorderError> audio =
      ParseAudio(Find(*map, "audio"));
  if (const auto* error = std::get_if<RecorderError>(&audio)) {
    result->Error(ErrorCodeName(error->code), error->message);
    return;
  }
  std::variant<CaptureTarget, RecorderError> source = ParseSource(Find(*map, "source"));
  if (const auto* error = std::get_if<RecorderError>(&source)) {
    result->Error(ErrorCodeName(error->code), error->message);
    return;
  }

  controller_->Start(
      {Utf8ToWide(*path), static_cast<uint32_t>(*fps), std::move(std::get<CaptureTarget>(source)),
       AsBool(Find(*map, "showCursor"), true), AsBool(Find(*map, "showBorder"), true),
       quality, resolution, AsBool(Find(*map, "hardwareEncoder"), false),
       std::get<std::optional<AudioCaptureOptions>>(audio)},
      [this, result](std::optional<RecorderError> error) {
        dispatcher_->Post([result, error = std::move(error)] {
          if (error) {
            result->Error(ErrorCodeName(error->code), error->message, ErrorDetails(*error));
          } else {
            result->Success();
          }
        });
      });
}

void DesktopScreenRecorderPlugin::ReplyDone(const std::optional<RecorderError>& error,
                                            Result result) {
  if (error) {
    result->Error(ErrorCodeName(error->code), error->message);
  } else {
    result->Success();
  }
}

void DesktopScreenRecorderPlugin::HandleStopRecording(Result result) {
  controller_->Stop([this, result](std::variant<RecordingResult, RecorderError> outcome) {
    dispatcher_->Post([result, outcome = std::move(outcome)] {
      if (const auto* error = std::get_if<RecorderError>(&outcome)) {
        result->Error(ErrorCodeName(error->code), error->message, ErrorDetails(*error));
        return;
      }
      result->Success(ResultMap(std::get<RecordingResult>(outcome)));
    });
  });
}

void DesktopScreenRecorderPlugin::HandleTakeScreenshot(const EncodableValue* arguments,
                                                       Result result) {
  const auto* map = arguments ? std::get_if<EncodableMap>(arguments) : nullptr;
  if (!map) {
    result->Error(ErrorCodeName(ErrorCode::kInvalidOutputPath), "Missing arguments.");
    return;
  }
  auto fail = [&result](const RecorderError& error) {
    result->Error(ErrorCodeName(error.code), error.message);
  };
  std::variant<ScreenshotDestination, RecorderError> destination =
      ParseDestination(Find(*map, "destination"));
  if (const auto* error = std::get_if<RecorderError>(&destination)) return fail(*error);
  std::variant<CaptureTarget, RecorderError> source = ParseSource(Find(*map, "source"));
  if (const auto* error = std::get_if<RecorderError>(&source)) return fail(*error);

  // Absent means PNG; an unknown name cannot be encoded.
  const EncodableValue* format_value = Find(*map, "format");
  const auto* format_name = format_value ? std::get_if<std::string>(format_value) : nullptr;
  const std::optional<ImageFormat> format =
      format_name ? ParseImageFormat(*format_name) : ImageFormat::kPng;
  if (!format) {
    return fail({ErrorCode::kInvalidImageFormat,
                 "Unsupported image format \"" + *format_name + "\".", std::nullopt});
  }
  const EncodableValue* quality_value = Find(*map, "quality");
  const std::optional<int64_t> quality =
      quality_value && !quality_value->IsNull() ? AsInteger(quality_value) : 90;
  if (!quality || *quality < 1 || *quality > 100) {
    return fail({ErrorCode::kInvalidImageFormat,
                 "Invalid argument: quality must be an integer from 1 to 100.", std::nullopt});
  }
  const EncodableValue* resolution_value = Find(*map, "resolution");
  const auto* resolution_name =
      resolution_value ? std::get_if<std::string>(resolution_value) : nullptr;
  const VideoResolution resolution =
      resolution_name ? ParseVideoResolution(*resolution_name).value_or(VideoResolution::kOriginal)
                      : VideoResolution::kOriginal;

  ScreenshotRequest request{std::move(std::get<CaptureTarget>(source)),
                            std::move(std::get<ScreenshotDestination>(destination)), *format,
                            static_cast<uint32_t>(*quality),
                            AsBool(Find(*map, "showCursor"), true), resolution};
  const std::optional<RecorderError> busy =
      controller_->RunWhenIdle([this, request = std::move(request), result] {
        std::variant<ScreenshotResult, RecorderError> outcome;
        try {
          outcome = screenshots_->Take(request);
        } catch (...) {
          outcome = ErrorFromCurrentException(ErrorCode::kCaptureUnavailable);
        }
        dispatcher_->Post([result, outcome = std::move(outcome)] {
          if (const auto* error = std::get_if<RecorderError>(&outcome)) {
            result->Error(ErrorCodeName(error->code), error->message, ErrorDetails(*error));
            return;
          }
          result->Success(ScreenshotMap(std::get<ScreenshotResult>(outcome)));
        });
      });
  if (busy) fail(*busy);
}

void DesktopScreenRecorderPlugin::SetEventSink(
    std::unique_ptr<flutter::EventSink<EncodableValue>> sink) {
  event_sink_ = std::move(sink);
}

void DesktopScreenRecorderPlugin::OnStateChanged(RecordingState state,
                                                 const RecorderError* async_error) {
  std::optional<RecorderError> error;
  if (async_error) error = *async_error;
  dispatcher_->Post([this, state, error = std::move(error)] {
    if (!event_sink_) return;
    event_sink_->Success(EncodableValue(RecordingStateName(state)));
    if (error) {
      event_sink_->Error(ErrorCodeName(error->code), error->message, ErrorDetails(*error));
    }
  });
}

void DesktopScreenRecorderPlugin::OnRecordingFinished(const RecordingResult& result) {
  dispatcher_->Post([this, event = ResultMap(result)] {
    if (event_sink_) event_sink_->Success(event);
  });
}

}  // namespace desktop_screen_recorder
