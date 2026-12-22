#include "channel_codec.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace desktop_screen_recorder {

namespace {

// The value of |key|; null if it is absent or null.
FlValue* Find(FlValue* map, const char* key) {
  FlValue* value = fl_value_lookup_string(map, key);
  return value && fl_value_get_type(value) != FL_VALUE_TYPE_NULL ? value : nullptr;
}

bool IsMap(FlValue* value) { return value && fl_value_get_type(value) == FL_VALUE_TYPE_MAP; }

// |fallback| when the value is absent or not a bool.
bool AsBool(FlValue* value, bool fallback) {
  return value && fl_value_get_type(value) == FL_VALUE_TYPE_BOOL ? fl_value_get_bool(value)
                                                                 : fallback;
}

std::optional<int64_t> AsInteger(FlValue* value) {
  if (!value || fl_value_get_type(value) != FL_VALUE_TYPE_INT) return std::nullopt;
  return fl_value_get_int(value);
}

std::optional<std::string> AsString(FlValue* value) {
  if (!value || fl_value_get_type(value) != FL_VALUE_TYPE_STRING) return std::nullopt;
  return fl_value_get_string(value);
}

RecorderError Invalid(ErrorCode code, std::string message) {
  return {code, std::move(message), std::nullopt};
}

// Absent or unknown means the original size.
VideoResolution ParseResolution(FlValue* value) {
  const auto name = AsString(value);
  return name ? ParseVideoResolution(*name).value_or(VideoResolution::kOriginal)
              : VideoResolution::kOriginal;
}

// An optional monitor id: absent or null means the primary monitor.
std::variant<std::string, RecorderError> ParseMonitorId(FlValue* source) {
  FlValue* value = Find(source, "monitorId");
  if (!value) return std::string();
  const auto id = AsString(value);
  if (!id || id->empty()) {
    return Invalid(ErrorCode::kMonitorNotFound,
                   "Invalid argument: monitorId must be a non-empty string or null.");
  }
  return *id;
}

std::variant<CaptureTarget, RecorderError> ParseRegion(FlValue* source) {
  auto monitor_id = ParseMonitorId(source);
  if (auto* error = std::get_if<RecorderError>(&monitor_id)) return *error;
  uint32_t values[4];
  const char* keys[] = {"x", "y", "width", "height"};
  for (int i = 0; i < 4; ++i) {
    const auto value = AsInteger(Find(source, keys[i]));
    if (!value || *value < 0 || *value > UINT32_MAX) {
      return Invalid(ErrorCode::kInvalidRegion, std::string("Invalid argument: region ") +
                                                    keys[i] + " must be a non-negative integer.");
    }
    values[i] = static_cast<uint32_t>(*value);
  }
  return RegionTarget{std::get<std::string>(std::move(monitor_id)),
                      FrameRect{values[0], values[1], values[2], values[3]}};
}

std::variant<CaptureTarget, RecorderError> ParseWindow(FlValue* source) {
  const auto id = AsInteger(Find(source, "windowId"));
  if (!id || *id == 0) {
    return Invalid(ErrorCode::kWindowNotFound,
                   "Invalid argument: windowId must be a non-zero integer.");
  }
  return WindowTarget{static_cast<PlatformWindow>(*id)};
}

// The `source` argument. Absent or null means the primary monitor.
std::variant<CaptureTarget, RecorderError> ParseSource(FlValue* source) {
  if (!source) return MonitorTarget{};
  const auto type = IsMap(source) ? AsString(Find(source, "type")) : std::nullopt;
  if (!type) {
    return Invalid(ErrorCode::kCaptureUnavailable,
                   "Invalid argument: source must be a map with a type.");
  }
  if (*type == "monitor") {
    auto monitor_id = ParseMonitorId(source);
    if (auto* error = std::get_if<RecorderError>(&monitor_id)) return *error;
    return MonitorTarget{std::get<std::string>(std::move(monitor_id))};
  }
  if (*type == "window") return ParseWindow(source);
  if (*type == "region") return ParseRegion(source);
  if (*type == "systemPicker") {
    return SystemPickerTarget{AsBool(Find(source, "reuseSelection"), false)};
  }
  return Invalid(ErrorCode::kCaptureUnavailable, "Unknown capture source type \"" + *type + "\".");
}

// The `audio` argument. Absent or null means no audio track.
std::variant<std::optional<AudioCaptureOptions>, RecorderError> ParseAudio(FlValue* audio) {
  if (!audio) return std::optional<AudioCaptureOptions>();
  if (!IsMap(audio)) {
    return Invalid(ErrorCode::kAudioUnavailable, "Invalid argument: audio must be a map.");
  }
  AudioCaptureOptions options;
  if (FlValue* value = Find(audio, "separateAudioPath")) {
    const auto path = AsString(value);
    if (!path || path->empty()) {
      return Invalid(ErrorCode::kInvalidOutputPath,
                     "Invalid argument: separateAudioPath must be a non-empty string or null.");
    }
    options.separate_audio_path = *path;
  }
  options.system_audio = AsBool(Find(audio, "systemAudio"), false);
  if (FlValue* microphone = Find(audio, "microphone")) {
    if (!IsMap(microphone)) {
      return Invalid(ErrorCode::kAudioDeviceNotFound,
                     "Invalid argument: microphone must be a map.");
    }
    MicrophoneOptions microphone_options;
    if (FlValue* value = Find(microphone, "deviceId")) {
      const auto id = AsString(value);
      if (!id || id->empty()) {
        return Invalid(ErrorCode::kAudioDeviceNotFound,
                       "Invalid argument: deviceId must be a non-empty string or null.");
      }
      microphone_options.device_id = *id;
    }
    options.microphone = std::move(microphone_options);
  }
  if (!options.system_audio && !options.microphone) {
    return Invalid(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  return std::optional<AudioCaptureOptions>(std::move(options));
}

// The `destination` argument of takeScreenshot.
std::variant<ScreenshotDestination, RecorderError> ParseDestination(FlValue* destination) {
  const auto type = IsMap(destination) ? AsString(Find(destination, "type")) : std::nullopt;
  if (type == "clipboard") return ClipboardDestination{};
  if (type == "file") {
    const auto path = AsString(Find(destination, "path"));
    if (path && !path->empty()) return FileDestination{*path};
  }
  return Invalid(ErrorCode::kInvalidOutputPath,
                 "Invalid argument: destination must be a file with a path or the clipboard.");
}

FlValuePtr NewMap() { return FlValuePtr(fl_value_new_map()); }

void Set(const FlValuePtr& map, const char* key, FlValue* value) {
  fl_value_set_string_take(map.get(), key, value);
}

void SetInt(const FlValuePtr& map, const char* key, int64_t value) {
  Set(map, key, fl_value_new_int(value));
}

void SetBool(const FlValuePtr& map, const char* key, bool value) {
  Set(map, key, fl_value_new_bool(value));
}

void SetString(const FlValuePtr& map, const char* key, const std::string& value) {
  Set(map, key, fl_value_new_string(value.c_str()));
}

void SetStringOrNull(const FlValuePtr& map, const char* key,
                     const std::optional<std::string>& value) {
  Set(map, key, value ? fl_value_new_string(value->c_str()) : fl_value_new_null());
}

}  // namespace

std::variant<RecordingOptions, RecorderError> ParseRecordingOptions(FlValue* arguments) {
  const bool is_map = IsMap(arguments);
  const auto path = is_map ? AsString(Find(arguments, "outputPath")) : std::nullopt;
  if (!path) return Invalid(ErrorCode::kInvalidOutputPath, "Missing argument: outputPath.");
  const auto fps = AsInteger(Find(arguments, "fps"));
  if (!fps || *fps <= 0 || *fps > 1000) {
    return Invalid(ErrorCode::kInvalidFps, "Missing or invalid argument: fps.");
  }
  auto audio = ParseAudio(Find(arguments, "audio"));
  if (auto* error = std::get_if<RecorderError>(&audio)) return *error;
  auto source = ParseSource(Find(arguments, "source"));
  if (auto* error = std::get_if<RecorderError>(&source)) return *error;

  RecordingOptions options;
  options.output_path = *path;
  options.fps = static_cast<uint32_t>(*fps);
  options.source = std::get<CaptureTarget>(std::move(source));
  options.show_cursor = AsBool(Find(arguments, "showCursor"), true);
  options.show_border = AsBool(Find(arguments, "showBorder"), true);
  // Absent means medium. An unknown name (from a newer Dart side) also falls
  // back to medium instead of failing the recording.
  if (const auto quality = AsString(Find(arguments, "quality"))) {
    options.quality = ParseVideoQuality(*quality).value_or(VideoQuality::kMedium);
  }
  options.resolution = ParseResolution(Find(arguments, "resolution"));
  options.hardware_encoder = AsBool(Find(arguments, "hardwareEncoder"), false);
  options.audio = std::get<std::optional<AudioCaptureOptions>>(std::move(audio));
  return options;
}

std::variant<ScreenshotRequest, RecorderError> ParseScreenshotRequest(FlValue* arguments) {
  if (!IsMap(arguments)) return Invalid(ErrorCode::kInvalidOutputPath, "Missing arguments.");
  auto destination = ParseDestination(Find(arguments, "destination"));
  if (auto* error = std::get_if<RecorderError>(&destination)) return *error;
  auto source = ParseSource(Find(arguments, "source"));
  if (auto* error = std::get_if<RecorderError>(&source)) return *error;

  ScreenshotRequest request;
  request.source = std::get<CaptureTarget>(std::move(source));
  request.destination = std::get<ScreenshotDestination>(std::move(destination));
  // Absent means PNG; an unknown name cannot be encoded.
  if (const auto name = AsString(Find(arguments, "format"))) {
    const auto format = ParseImageFormat(*name);
    if (!format) {
      return Invalid(ErrorCode::kInvalidImageFormat,
                     "Unsupported image format \"" + *name + "\".");
    }
    request.format = *format;
  }
  if (FlValue* value = Find(arguments, "quality")) {
    const auto quality = AsInteger(value);
    if (!quality || *quality < 1 || *quality > 100) {
      return Invalid(ErrorCode::kInvalidImageFormat,
                     "Invalid argument: quality must be an integer from 1 to 100.");
    }
    request.quality = static_cast<uint32_t>(*quality);
  }
  request.show_cursor = AsBool(Find(arguments, "showCursor"), true);
  request.resolution = ParseResolution(Find(arguments, "resolution"));
  return request;
}

FlValuePtr ToFlValue(const Capabilities& capabilities) {
  FlValuePtr map = NewMap();
  SetBool(map, "monitors", capabilities.monitors);
  SetBool(map, "windows", capabilities.windows);
  SetBool(map, "regions", capabilities.regions);
  SetBool(map, "systemPicker", capabilities.system_picker);
  SetBool(map, "audio", capabilities.audio);
  SetBool(map, "screenshots", capabilities.screenshots);
  SetBool(map, "hardwareEncoder", capabilities.hardware_encoder);
  return map;
}

FlValuePtr ToFlValue(const std::vector<MonitorInfo>& monitors) {
  FlValuePtr list(fl_value_new_list());
  for (const MonitorInfo& monitor : monitors) {
    FlValuePtr map = NewMap();
    SetString(map, "id", monitor.id);
    SetString(map, "name", monitor.name);
    SetInt(map, "x", monitor.x);
    SetInt(map, "y", monitor.y);
    SetInt(map, "width", monitor.width);
    SetInt(map, "height", monitor.height);
    SetBool(map, "isPrimary", monitor.is_primary);
    fl_value_append_take(list.get(), map.release());
  }
  return list;
}

FlValuePtr ToFlValue(const std::vector<WindowInfo>& windows) {
  FlValuePtr list(fl_value_new_list());
  for (const WindowInfo& window : windows) {
    FlValuePtr map = NewMap();
    SetInt(map, "id", static_cast<int64_t>(window.handle));
    SetString(map, "title", window.title);
    SetString(map, "processName", window.process_name);
    SetInt(map, "x", window.x);
    SetInt(map, "y", window.y);
    SetInt(map, "width", window.width);
    SetInt(map, "height", window.height);
    SetBool(map, "isMinimized", window.is_minimized);
    fl_value_append_take(list.get(), map.release());
  }
  return list;
}

FlValuePtr ToFlValue(const std::vector<AudioDeviceInfo>& devices) {
  FlValuePtr list(fl_value_new_list());
  for (const AudioDeviceInfo& device : devices) {
    FlValuePtr map = NewMap();
    SetString(map, "id", device.id);
    SetString(map, "name", device.name);
    SetBool(map, "isDefault", device.is_default);
    fl_value_append_take(list.get(), map.release());
  }
  return list;
}

FlValuePtr ToFlValue(const RecordingResult& result) {
  FlValuePtr encoder = NewMap();
  SetBool(encoder, "hardware", result.encoder.hardware);
  SetStringOrNull(encoder, "name",
                  result.encoder.name.empty() ? std::nullopt
                                              : std::optional<std::string>(result.encoder.name));
  FlValuePtr map = NewMap();
  SetString(map, "path", result.path);
  SetInt(map, "durationMicros", result.duration_hns / 10);  // From 100 ns units.
  SetInt(map, "width", result.width);
  SetInt(map, "height", result.height);
  SetString(map, "endReason", EndReasonName(result.end_reason));
  SetStringOrNull(map, "audioPath", result.audio_path);
  Set(map, "encoder", encoder.release());
  return map;
}

FlValuePtr ToFlValue(const ScreenshotResult& screenshot) {
  FlValuePtr map = NewMap();
  SetStringOrNull(map, "path", screenshot.path);
  SetInt(map, "width", screenshot.width);
  SetInt(map, "height", screenshot.height);
  return map;
}

FlValuePtr ErrorDetails(const RecorderError& error) {
  if (!error.hresult) return nullptr;
  FlValuePtr map = NewMap();
  SetInt(map, "errno", *error.hresult);
  return map;
}

}  // namespace desktop_screen_recorder
