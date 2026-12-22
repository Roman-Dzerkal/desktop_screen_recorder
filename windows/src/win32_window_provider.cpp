#include "win32_window_provider.h"

#include <dwmapi.h>

#include <string>

namespace desktop_screen_recorder {

namespace {

std::wstring Title(HWND window) {
  const int length = GetWindowTextLengthW(window);
  if (length <= 0) return {};
  std::wstring title(static_cast<size_t>(length) + 1, L'\0');
  title.resize(static_cast<size_t>(GetWindowTextW(window, title.data(), length + 1)));
  return title;
}

std::wstring ClassName(HWND window) {
  wchar_t name[256] = {};
  const int length = GetClassNameW(window, name, 256);
  return std::wstring(name, length > 0 ? static_cast<size_t>(length) : 0);
}

std::wstring ProcessName(HWND window) {
  DWORD process_id = 0;
  GetWindowThreadProcessId(window, &process_id);
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
  if (!process) return {};  // E.g. an elevated process.
  wchar_t path[MAX_PATH] = {};
  DWORD size = MAX_PATH;
  const BOOL ok = QueryFullProcessImageNameW(process, 0, path, &size);
  CloseHandle(process);
  if (!ok) return {};
  const std::wstring full(path, size);
  const size_t slash = full.find_last_of(L"\\/");
  return slash == std::wstring::npos ? full : full.substr(slash + 1);
}

// The visible frame, without the invisible resize borders that
// GetWindowRect includes on Windows 10 and later.
RECT Bounds(HWND window) {
  RECT rect{};
  if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect)))) {
    GetWindowRect(window, &rect);
  }
  return rect;
}

BOOL CALLBACK Collect(HWND window, LPARAM param) {
  if (!Win32WindowProvider::IsCapturable(window)) return TRUE;
  const RECT rect = Bounds(window);
  auto* windows = reinterpret_cast<std::vector<WindowInfo>*>(param);
  windows->push_back({window, Title(window), ProcessName(window), rect.left, rect.top,
                      static_cast<uint32_t>(rect.right - rect.left),
                      static_cast<uint32_t>(rect.bottom - rect.top), IsIconic(window) != FALSE});
  return TRUE;
}

}  // namespace

bool Win32WindowProvider::IsCapturable(HWND window) {
  if (!IsWindow(window) || !IsWindowVisible(window)) return false;
  // Owned windows (dialogs, popups) appear only if they ask for a taskbar
  // button, as in Alt+Tab.
  const LONG_PTR ex_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
  if (ex_style & WS_EX_TOOLWINDOW) return false;
  if (GetWindow(window, GW_OWNER) && !(ex_style & WS_EX_APPWINDOW)) return false;
  DWORD cloaked = 0;
  if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
      cloaked) {
    return false;
  }
  if (GetWindowTextLengthW(window) == 0) return false;
  const std::wstring class_name = ClassName(window);
  // The desktop ("Program Manager") is recorded as a monitor instead.
  return class_name != L"Progman" && class_name != L"WorkerW";
}

std::vector<WindowInfo> Win32WindowProvider::List() const {
  // Physical pixels regardless of the host's DPI awareness.
  const DPI_AWARENESS_CONTEXT previous_awareness =
      SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  std::vector<WindowInfo> windows;
  EnumWindows(Collect, reinterpret_cast<LPARAM>(&windows));
  if (previous_awareness) SetThreadDpiAwarenessContext(previous_awareness);
  return windows;
}

}  // namespace desktop_screen_recorder
