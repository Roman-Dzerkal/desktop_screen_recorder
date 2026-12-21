#ifndef DESKTOP_SCREEN_RECORDER_STRING_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_STRING_UTILS_H_

#include <windows.h>

#include <string>

namespace desktop_screen_recorder {

// Dart strings cross the channel as UTF-8; Windows APIs take UTF-16.
inline std::wstring Utf8ToWide(const std::string& text) {
  if (text.empty()) return {};
  const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0);
  if (length <= 0) return {};
  std::wstring result(static_cast<size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                      static_cast<int>(text.size()), result.data(), length);
  return result;
}

inline std::string WideToUtf8(const std::wstring& text) {
  if (text.empty()) return {};
  const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(),
                                         static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
  if (length <= 0) return {};
  std::string result(static_cast<size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                      result.data(), length, nullptr, nullptr);
  return result;
}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_STRING_UTILS_H_
