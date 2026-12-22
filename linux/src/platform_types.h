#ifndef DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
#define DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_

#include <cstdint>
#include <string>

// A string literal of PlatformString.
#define DSR_TEXT(text) text

namespace desktop_screen_recorder {

// The Linux types behind the shared code in common/.
using PlatformString = std::string;  // Paths, ids and names: UTF-8.
using PlatformErrorCode = int;       // An errno value.
using PlatformWindow = uint64_t;     // An X11 window id.

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
