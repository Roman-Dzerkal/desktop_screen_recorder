#ifndef DESKTOP_SCREEN_RECORDER_HRESULT_ERRORS_H_
#define DESKTOP_SCREEN_RECORDER_HRESULT_ERRORS_H_

#include <windows.h>

#include <string>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// "<what> (HRESULT 0x80070005)."
std::string DescribeHresult(const char* what, HRESULT hr);

// Throws RecorderErrorException(code) if |hr| failed.
void CheckHresult(HRESULT hr, ErrorCode code, const char* what);

// The error for a file that could not be created: kFileAccessDenied,
// kInvalidOutputPath, or |otherwise|.
ErrorCode FileOpenErrorCode(HRESULT hr, ErrorCode otherwise);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_HRESULT_ERRORS_H_
