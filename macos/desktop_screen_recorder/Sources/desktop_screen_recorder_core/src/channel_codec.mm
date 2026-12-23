#include "channel_codec.h"

#import <CoreFoundation/CoreFoundation.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#import "desktop_screen_recorder_core/DSRChannel.h"

namespace desktop_screen_recorder {

namespace {

bool IsMap(id value) { return [value isKindOfClass:[NSDictionary class]]; }

// The value of |key|; nil if it is absent or null.
id Find(id map, NSString* key) {
  if (!IsMap(map)) return nil;
  id value = static_cast<NSDictionary*>(map)[key];
  return value == [NSNull null] ? nil : value;
}

bool IsBoolean(id value) {
  return [value isKindOfClass:[NSNumber class]] &&
         CFGetTypeID((__bridge CFTypeRef)value) == CFBooleanGetTypeID();
}

// |fallback| when the value is absent or not a bool.
bool AsBool(id value, bool fallback) {
  return IsBoolean(value) ? [static_cast<NSNumber*>(value) boolValue] : fallback;
}

// Only integers: a bool or a double is not one.
std::optional<int64_t> AsInteger(id value) {
  if (![value isKindOfClass:[NSNumber class]] || IsBoolean(value) ||
      CFNumberIsFloatType((__bridge CFNumberRef)value)) {
    return std::nullopt;
  }
  return [static_cast<NSNumber*>(value) longLongValue];
}

std::optional<std::string> AsString(id value) {
  if (![value isKindOfClass:[NSString class]]) return std::nullopt;
  const char* utf8 = [static_cast<NSString*>(value) UTF8String];
  return utf8 ? std::optional<std::string>(utf8) : std::nullopt;
}

NSString* ToNSString(const std::string& value) {
  NSString* string = [[NSString alloc] initWithBytes:value.data()
                                              length:value.size()
                                            encoding:NSUTF8StringEncoding];
  return string ?: @"";
}

id ToNSStringOrNull(const std::optional<std::string>& value) {
  return value ? static_cast<id>(ToNSString(*value)) : [NSNull null];
}

RecorderError Invalid(ErrorCode code, std::string message) {
  return {code, std::move(message), std::nullopt};
}

// Absent or unknown means the original size.
VideoResolution ParseResolution(id value) {
  const auto name = AsString(value);
  return name ? ParseVideoResolution(*name).value_or(VideoResolution::kOriginal)
              : VideoResolution::kOriginal;
}

// An optional monitor id: absent or null means the primary monitor.
std::variant<std::string, RecorderError> ParseMonitorId(id source) {
  id value = Find(source, @"monitorId");
  if (!value) return std::string();
  const auto monitor_id = AsString(value);
  if (!monitor_id || monitor_id->empty()) {
    return Invalid(ErrorCode::kMonitorNotFound,
                   "Invalid argument: monitorId must be a non-empty string or null.");
  }
  return *monitor_id;
}

std::variant<CaptureTarget, RecorderError> ParseRegion(id source) {
  auto monitor_id = ParseMonitorId(source);
  if (auto* error = std::get_if<RecorderError>(&monitor_id)) return *error;
  uint32_t values[4];
  NSString* keys[] = {@"x", @"y", @"width", @"height"};
  for (int i = 0; i < 4; ++i) {
    const auto value = AsInteger(Find(source, keys[i]));
    if (!value || *value < 0 || *value > UINT32_MAX) {
      return Invalid(ErrorCode::kInvalidRegion, std::string("Invalid argument: region ") +
                                                    keys[i].UTF8String +
                                                    " must be a non-negative integer.");
    }
    values[i] = static_cast<uint32_t>(*value);
  }
  return RegionTarget{std::get<std::string>(std::move(monitor_id)),
                      FrameRect{values[0], values[1], values[2], values[3]}};
}

std::variant<CaptureTarget, RecorderError> ParseWindow(id source) {
  // A CGWindowID is 32 bits wide.
  const auto window_id = AsInteger(Find(source, @"windowId"));
  if (!window_id || *window_id <= 0 || *window_id > UINT32_MAX) {
    return Invalid(ErrorCode::kWindowNotFound,
                   "Invalid argument: windowId must be a positive 32-bit integer.");
  }
  return WindowTarget{static_cast<PlatformWindow>(*window_id)};
}

// The `source` argument. Absent or null means the primary monitor.
std::variant<CaptureTarget, RecorderError> ParseSource(id source) {
  if (!source) return MonitorTarget{};
  const auto type = AsString(Find(source, @"type"));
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
    return SystemPickerTarget{AsBool(Find(source, @"reuseSelection"), false)};
  }
  return Invalid(ErrorCode::kCaptureUnavailable, "Unknown capture source type \"" + *type + "\".");
}

// The `audio` argument. Absent or null means no audio track.
std::variant<std::optional<AudioCaptureOptions>, RecorderError> ParseAudio(id audio) {
  if (!audio) return std::optional<AudioCaptureOptions>();
  if (!IsMap(audio)) {
    return Invalid(ErrorCode::kAudioUnavailable, "Invalid argument: audio must be a map.");
  }
  AudioCaptureOptions options;
  if (id value = Find(audio, @"separateAudioPath")) {
    const auto path = AsString(value);
    if (!path || path->empty()) {
      return Invalid(ErrorCode::kInvalidOutputPath,
                     "Invalid argument: separateAudioPath must be a non-empty string or null.");
    }
    options.separate_audio_path = *path;
  }
  options.system_audio = AsBool(Find(audio, @"systemAudio"), false);
  if (id microphone = Find(audio, @"microphone")) {
    if (!IsMap(microphone)) {
      return Invalid(ErrorCode::kAudioDeviceNotFound,
                     "Invalid argument: microphone must be a map.");
    }
    MicrophoneOptions microphone_options;
    if (id value = Find(microphone, @"deviceId")) {
      const auto device_id = AsString(value);
      if (!device_id || device_id->empty()) {
        return Invalid(ErrorCode::kAudioDeviceNotFound,
                       "Invalid argument: deviceId must be a non-empty string or null.");
      }
      microphone_options.device_id = *device_id;
    }
    options.microphone = std::move(microphone_options);
  }
  if (!options.system_audio && !options.microphone) {
    return Invalid(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  return std::optional<AudioCaptureOptions>(std::move(options));
}

// The `destination` argument of takeScreenshot.
std::variant<ScreenshotDestination, RecorderError> ParseDestination(id destination) {
  const auto type = AsString(Find(destination, @"type"));
  if (type == "clipboard") return ClipboardDestination{};
  if (type == "file") {
    const auto path = AsString(Find(destination, @"path"));
    if (path && !path->empty()) return FileDestination{*path};
  }
  return Invalid(ErrorCode::kInvalidOutputPath,
                 "Invalid argument: destination must be a file with a path or the clipboard.");
}

}  // namespace

std::variant<RecordingOptions, RecorderError> ParseRecordingOptions(id arguments) {
  const auto path = AsString(Find(arguments, @"outputPath"));
  if (!path) return Invalid(ErrorCode::kInvalidOutputPath, "Missing argument: outputPath.");
  const auto fps = AsInteger(Find(arguments, @"fps"));
  if (!fps || *fps <= 0 || *fps > 1000) {
    return Invalid(ErrorCode::kInvalidFps, "Missing or invalid argument: fps.");
  }
  auto audio = ParseAudio(Find(arguments, @"audio"));
  if (auto* error = std::get_if<RecorderError>(&audio)) return *error;
  auto source = ParseSource(Find(arguments, @"source"));
  if (auto* error = std::get_if<RecorderError>(&source)) return *error;

  RecordingOptions options;
  options.output_path = *path;
  options.fps = static_cast<uint32_t>(*fps);
  options.source = std::get<CaptureTarget>(std::move(source));
  options.show_cursor = AsBool(Find(arguments, @"showCursor"), true);
  options.show_border = AsBool(Find(arguments, @"showBorder"), true);
  // Absent means medium. An unknown name (from a newer Dart side) also falls
  // back to medium instead of failing the recording.
  if (const auto quality = AsString(Find(arguments, @"quality"))) {
    options.quality = ParseVideoQuality(*quality).value_or(VideoQuality::kMedium);
  }
  options.resolution = ParseResolution(Find(arguments, @"resolution"));
  options.hardware_encoder = AsBool(Find(arguments, @"hardwareEncoder"), false);
  options.audio = std::get<std::optional<AudioCaptureOptions>>(std::move(audio));
  return options;
}

std::variant<ScreenshotRequest, RecorderError> ParseScreenshotRequest(id arguments) {
  if (!IsMap(arguments)) return Invalid(ErrorCode::kInvalidOutputPath, "Missing arguments.");
  auto destination = ParseDestination(Find(arguments, @"destination"));
  if (auto* error = std::get_if<RecorderError>(&destination)) return *error;
  auto source = ParseSource(Find(arguments, @"source"));
  if (auto* error = std::get_if<RecorderError>(&source)) return *error;

  ScreenshotRequest request;
  request.source = std::get<CaptureTarget>(std::move(source));
  request.destination = std::get<ScreenshotDestination>(std::move(destination));
  // Absent means PNG; an unknown name cannot be encoded.
  if (const auto name = AsString(Find(arguments, @"format"))) {
    const auto format = ParseImageFormat(*name);
    if (!format) {
      return Invalid(ErrorCode::kInvalidImageFormat,
                     "Unsupported image format \"" + *name + "\".");
    }
    request.format = *format;
  }
  if (id value = Find(arguments, @"quality")) {
    const auto quality = AsInteger(value);
    if (!quality || *quality < 1 || *quality > 100) {
      return Invalid(ErrorCode::kInvalidImageFormat,
                     "Invalid argument: quality must be an integer from 1 to 100.");
    }
    request.quality = static_cast<uint32_t>(*quality);
  }
  request.show_cursor = AsBool(Find(arguments, @"showCursor"), true);
  request.resolution = ParseResolution(Find(arguments, @"resolution"));
  return request;
}

id ToChannelValue(const Capabilities& capabilities) {
  return @{
    @"monitors" : @(capabilities.monitors),
    @"windows" : @(capabilities.windows),
    @"regions" : @(capabilities.regions),
    @"systemPicker" : @(capabilities.system_picker),
    @"audio" : @(capabilities.audio),
    @"screenshots" : @(capabilities.screenshots),
    @"hardwareEncoder" : @(capabilities.hardware_encoder),
  };
}

id ToChannelValue(const std::vector<MonitorInfo>& monitors) {
  NSMutableArray* list = [NSMutableArray arrayWithCapacity:monitors.size()];
  for (const MonitorInfo& monitor : monitors) {
    [list addObject:@{
      @"id" : ToNSString(monitor.id),
      @"name" : ToNSString(monitor.name),
      @"x" : @(monitor.x),
      @"y" : @(monitor.y),
      @"width" : @(monitor.width),
      @"height" : @(monitor.height),
      @"isPrimary" : @(monitor.is_primary),
    }];
  }
  return list;
}

id ToChannelValue(const std::vector<WindowInfo>& windows) {
  NSMutableArray* list = [NSMutableArray arrayWithCapacity:windows.size()];
  for (const WindowInfo& window : windows) {
    [list addObject:@{
      @"id" : @(static_cast<int64_t>(window.handle)),
      @"title" : ToNSString(window.title),
      @"processName" : ToNSString(window.process_name),
      @"x" : @(window.x),
      @"y" : @(window.y),
      @"width" : @(window.width),
      @"height" : @(window.height),
      @"isMinimized" : @(window.is_minimized),
    }];
  }
  return list;
}

id ToChannelValue(const std::vector<AudioDeviceInfo>& devices) {
  NSMutableArray* list = [NSMutableArray arrayWithCapacity:devices.size()];
  for (const AudioDeviceInfo& device : devices) {
    [list addObject:@{
      @"id" : ToNSString(device.id),
      @"name" : ToNSString(device.name),
      @"isDefault" : @(device.is_default),
    }];
  }
  return list;
}

id ToChannelValue(const RecordingResult& result) {
  return @{
    @"path" : ToNSString(result.path),
    @"durationMicros" : @(result.duration_hns / 10),  // From 100 ns units.
    @"width" : @(result.width),
    @"height" : @(result.height),
    @"endReason" : @(EndReasonName(result.end_reason)),
    @"audioPath" : ToNSStringOrNull(result.audio_path),
    @"encoder" : @{
      @"hardware" : @(result.encoder.hardware),
      @"name" : result.encoder.name.empty() ? [NSNull null] : ToNSString(result.encoder.name),
    },
  };
}

id ToChannelValue(const ScreenshotResult& screenshot) {
  return @{
    @"path" : ToNSStringOrNull(screenshot.path),
    @"width" : @(screenshot.width),
    @"height" : @(screenshot.height),
  };
}

DSRChannelError* ToChannelError(const RecorderError& error) {
  id details = error.hresult ? @{@"status" : @(*error.hresult)} : nil;
  return [[DSRChannelError alloc] initWithCode:@(ErrorCodeName(error.code))
                                       message:ToNSString(error.message)
                                       details:details];
}

}  // namespace desktop_screen_recorder
