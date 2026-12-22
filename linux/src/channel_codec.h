#ifndef DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_
#define DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_

#include <flutter_linux/flutter_linux.h>

#include <memory>
#include <variant>
#include <vector>

#include "audio_device_provider.h"
#include "capabilities.h"
#include "monitor_provider.h"
#include "recorder_controller.h"
#include "recorder_error.h"
#include "recording_session_interface.h"
#include "screenshot.h"
#include "window_provider.h"

namespace desktop_screen_recorder {

// Translates between channel values and the native types. See the channel
// contract in CLAUDE.md.

struct FlValueUnref {
  void operator()(FlValue* value) const { fl_value_unref(value); }
};
using FlValuePtr = std::unique_ptr<FlValue, FlValueUnref>;

// Arguments of startRecording and takeScreenshot. |arguments| may be null.
std::variant<RecordingOptions, RecorderError> ParseRecordingOptions(FlValue* arguments);
std::variant<ScreenshotRequest, RecorderError> ParseScreenshotRequest(FlValue* arguments);

FlValuePtr ToFlValue(const Capabilities& capabilities);
FlValuePtr ToFlValue(const std::vector<MonitorInfo>& monitors);
FlValuePtr ToFlValue(const std::vector<WindowInfo>& windows);
FlValuePtr ToFlValue(const std::vector<AudioDeviceInfo>& devices);
FlValuePtr ToFlValue(const RecordingResult& result);
FlValuePtr ToFlValue(const ScreenshotResult& screenshot);

// PlatformException.details: a map with the system error, or null.
FlValuePtr ErrorDetails(const RecorderError& error);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_
