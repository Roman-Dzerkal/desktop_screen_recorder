#ifndef DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
#define DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_

#include <cstdint>
#include <string>

// A string literal of PlatformString.
#define DSR_TEXT(text) text

namespace desktop_screen_recorder {

// The macOS types behind the shared code in common/.
using PlatformString = std::string;  // Paths, ids and names: UTF-8.
using PlatformErrorCode = int32_t;   // An OSStatus, an NSError code or an errno value.
using PlatformWindow = uint32_t;     // A CGWindowID.

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
