#ifndef DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
#define DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_

#include <windows.h>

#include <string>

// A string literal of PlatformString.
#define DSR_TEXT(text) L##text

namespace desktop_screen_recorder {

// The Windows types behind the shared code in common/.
using PlatformString = std::wstring;  // Paths, ids and names: UTF-16.
using PlatformErrorCode = HRESULT;
using PlatformWindow = HWND;

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PLATFORM_TYPES_H_
