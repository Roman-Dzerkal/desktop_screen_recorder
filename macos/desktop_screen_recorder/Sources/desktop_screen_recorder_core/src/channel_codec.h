#ifndef DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_
#define DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_

#import <Foundation/Foundation.h>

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

@class DSRChannelError;

namespace desktop_screen_recorder {

// Translates between channel values (Flutter's standard message codec:
// NSNull, NSNumber, NSString, NSArray, NSDictionary) and the native types.
// See the channel contract in CLAUDE.md.

// Arguments of startRecording and takeScreenshot. |arguments| may be nil.
std::variant<RecordingOptions, RecorderError> ParseRecordingOptions(id arguments);
std::variant<ScreenshotRequest, RecorderError> ParseScreenshotRequest(id arguments);

id ToChannelValue(const Capabilities& capabilities);
id ToChannelValue(const std::vector<MonitorInfo>& monitors);
id ToChannelValue(const std::vector<WindowInfo>& windows);
id ToChannelValue(const std::vector<AudioDeviceInfo>& devices);
id ToChannelValue(const RecordingResult& result);
id ToChannelValue(const ScreenshotResult& screenshot);

// The error as Dart gets it: details are {status: n} with the OSStatus or
// error code, or null.
DSRChannelError* ToChannelError(const RecorderError& error);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CHANNEL_CODEC_H_
