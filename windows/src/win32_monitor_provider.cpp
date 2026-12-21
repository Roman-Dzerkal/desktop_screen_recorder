#include "win32_monitor_provider.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace desktop_screen_recorder {

namespace {

// GDI device name ("\\.\DISPLAY1") -> monitor friendly name. Displays
// without a name (some built-in panels) and failures are left out.
std::map<std::wstring, std::wstring> FriendlyNames() {
  std::vector<DISPLAYCONFIG_PATH_INFO> paths;
  std::vector<DISPLAYCONFIG_MODE_INFO> modes;
  LONG status;
  do {
    UINT32 path_count = 0;
    UINT32 mode_count = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) !=
        ERROR_SUCCESS) {
      return {};
    }
    paths.resize(path_count);
    modes.resize(mode_count);
    status = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(),
                                &mode_count, modes.data(), nullptr);
    paths.resize(path_count);
  } while (status == ERROR_INSUFFICIENT_BUFFER);  // The layout changed meanwhile.
  if (status != ERROR_SUCCESS) return {};

  std::map<std::wstring, std::wstring> names;
  for (const DISPLAYCONFIG_PATH_INFO& path : paths) {
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
    source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    source.header.size = sizeof(source);
    source.header.adapterId = path.sourceInfo.adapterId;
    source.header.id = path.sourceInfo.id;
    if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS) continue;

    DISPLAYCONFIG_TARGET_DEVICE_NAME target = {};
    target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    target.header.size = sizeof(target);
    target.header.adapterId = path.targetInfo.adapterId;
    target.header.id = path.targetInfo.id;
    if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) continue;
    if (target.monitorFriendlyDeviceName[0] == L'\0') continue;

    // In clone mode several targets share a source; keep the first name.
    names.emplace(source.viewGdiDeviceName, target.monitorFriendlyDeviceName);
  }
  return names;
}

BOOL CALLBACK AddMonitor(HMONITOR handle, HDC, LPRECT, LPARAM context) {
  MONITORINFOEXW info = {};
  info.cbSize = sizeof(info);
  if (GetMonitorInfoW(handle, &info)) {
    const RECT& r = info.rcMonitor;
    reinterpret_cast<std::vector<MonitorInfo>*>(context)->push_back(MonitorInfo{
        info.szDevice,
        L"",
        r.left,
        r.top,
        static_cast<uint32_t>(r.right - r.left),
        static_cast<uint32_t>(r.bottom - r.top),
        (info.dwFlags & MONITORINFOF_PRIMARY) != 0,
        handle,
    });
  }
  return TRUE;
}

}  // namespace

std::vector<MonitorInfo> Win32MonitorProvider::List() const {
  // Physical pixels regardless of the host's DPI awareness: a DPI-unaware
  // process would get scaled (virtualized) monitor rectangles.
  const DPI_AWARENESS_CONTEXT previous_awareness =
      SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  std::vector<MonitorInfo> monitors;
  const BOOL listed =
      EnumDisplayMonitors(nullptr, nullptr, AddMonitor, reinterpret_cast<LPARAM>(&monitors));
  if (previous_awareness) SetThreadDpiAwarenessContext(previous_awareness);
  if (!listed) return {};

  const auto names = FriendlyNames();
  for (MonitorInfo& monitor : monitors) {
    if (auto it = names.find(monitor.id); it != names.end()) monitor.name = it->second;
  }

  // Primary first, then left to right, top to bottom.
  std::sort(monitors.begin(), monitors.end(), [](const MonitorInfo& a, const MonitorInfo& b) {
    return std::make_tuple(!a.is_primary, a.x, a.y) < std::make_tuple(!b.is_primary, b.x, b.y);
  });
  return monitors;
}

}  // namespace desktop_screen_recorder
