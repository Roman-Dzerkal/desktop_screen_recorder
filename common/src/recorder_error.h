#ifndef DESKTOP_SCREEN_RECORDER_RECORDER_ERROR_H_
#define DESKTOP_SCREEN_RECORDER_RECORDER_ERROR_H_

#include <cstdint>
#include <exception>
#include <optional>
#include <string>

#include "platform_types.h"

namespace desktop_screen_recorder {

// Mirrors RecorderErrorCode in lib/src/exceptions/recorder_exception.dart.
enum class ErrorCode {
  kUnsupportedPlatform,
  kCaptureUnavailable,
  kEncoderUnavailable,
  kInvalidOutputPath,
  kFileAccessDenied,
  kAlreadyRecording,
  kNotRecording,
  kInvalidFps,
  kRecordingFailed,
  kFinalizationFailed,
  kMonitorNotFound,
  kWindowNotFound,
  kInvalidRegion,
  kAudioDeviceNotFound,
  kAudioUnavailable,
  kNotPaused,
  kInvalidImageFormat,
  kSelectionCancelled,
  kPermissionDenied,
};

// Name sent to Dart as PlatformException.code. Must match the Dart enum.
inline const char* ErrorCodeName(ErrorCode code) {
  switch (code) {
    case ErrorCode::kUnsupportedPlatform: return "unsupportedPlatform";
    case ErrorCode::kCaptureUnavailable: return "captureUnavailable";
    case ErrorCode::kEncoderUnavailable: return "encoderUnavailable";
    case ErrorCode::kInvalidOutputPath: return "invalidOutputPath";
    case ErrorCode::kFileAccessDenied: return "fileAccessDenied";
    case ErrorCode::kAlreadyRecording: return "alreadyRecording";
    case ErrorCode::kNotRecording: return "notRecording";
    case ErrorCode::kInvalidFps: return "invalidFps";
    case ErrorCode::kRecordingFailed: return "recordingFailed";
    case ErrorCode::kFinalizationFailed: return "finalizationFailed";
    case ErrorCode::kMonitorNotFound: return "monitorNotFound";
    case ErrorCode::kWindowNotFound: return "windowNotFound";
    case ErrorCode::kInvalidRegion: return "invalidRegion";
    case ErrorCode::kAudioDeviceNotFound: return "audioDeviceNotFound";
    case ErrorCode::kAudioUnavailable: return "audioUnavailable";
    case ErrorCode::kNotPaused: return "notPaused";
    case ErrorCode::kInvalidImageFormat: return "invalidImageFormat";
    case ErrorCode::kSelectionCancelled: return "selectionCancelled";
    case ErrorCode::kPermissionDenied: return "permissionDenied";
  }
  return "unknown";
}

struct RecorderError {
  ErrorCode code;
  std::string message;
  // HRESULT on Windows, errno on Linux, OSStatus or error code on macOS.
  std::optional<PlatformErrorCode> hresult;
};

// Thrown by native components; converted to a PlatformException at the
// channel boundary.
class RecorderErrorException : public std::exception {
 public:
  explicit RecorderErrorException(RecorderError error)
      : error_(std::move(error)) {}

  RecorderErrorException(ErrorCode code, std::string message,
                         std::optional<PlatformErrorCode> hresult = std::nullopt)
      : error_{code, std::move(message), hresult} {}

  const RecorderError& error() const { return error_; }
  const char* what() const noexcept override { return error_.message.c_str(); }

 private:
  RecorderError error_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDER_ERROR_H_
