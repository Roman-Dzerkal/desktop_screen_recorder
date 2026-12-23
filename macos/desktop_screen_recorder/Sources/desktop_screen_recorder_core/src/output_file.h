#ifndef DESKTOP_SCREEN_RECORDER_OUTPUT_FILE_H_
#define DESKTOP_SCREEN_RECORDER_OUTPUT_FILE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// The error to report when opening a file for writing failed with
// |error_number|: kInvalidOutputPath or kFileAccessDenied, or |otherwise|.
ErrorCode FileOpenErrorCode(int error_number, ErrorCode otherwise);

// Creates an empty file at |path|, replacing an existing one, to find out
// early and precisely whether it can be written. Throws
// RecorderErrorException with the errno value.
void CreateOutputFile(const std::string& path);

// Writes |bytes| to |path|, replacing an existing file. Throws
// RecorderErrorException(kFileAccessDenied) with the errno value.
void WriteFile(const std::string& path, const std::vector<uint8_t>& bytes);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_OUTPUT_FILE_H_
