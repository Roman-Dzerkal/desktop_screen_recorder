#include "cg_monitor_provider.h"

#import <AppKit/AppKit.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace desktop_screen_recorder {

namespace {

std::vector<CGDirectDisplayID> ActiveDisplays() {
  uint32_t count = 0;
  if (CGGetActiveDisplayList(0, nullptr, &count) != kCGErrorSuccess || count == 0) return {};
  std::vector<CGDirectDisplayID> displays(count);
  if (CGGetActiveDisplayList(count, displays.data(), &count) != kCGErrorSuccess) return {};
  displays.resize(count);
  return displays;
}

std::string DisplayName(CGDirectDisplayID display) {
  if (![NSThread isMainThread]) return "";
  for (NSScreen* screen in NSScreen.screens) {
    if ([screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue] == display) {
      return screen.localizedName.UTF8String ?: "";
    }
  }
  return "";
}

// Pixels per point of |display|; 0 if unknown.
double PixelScale(CGDirectDisplayID display) {
  const CGRect bounds = CGDisplayBounds(display);
  CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display);
  if (!mode) return 0;
  const size_t width = CGDisplayModeGetPixelWidth(mode);
  CGDisplayModeRelease(mode);
  return bounds.size.width > 0 ? static_cast<double>(width) / bounds.size.width : 0;
}

}  // namespace

std::vector<MonitorInfo> CgMonitorProvider::List() const {
  @autoreleasepool {
    const CGDirectDisplayID main = CGMainDisplayID();
    std::vector<MonitorInfo> monitors;
    for (const CGDirectDisplayID display : ActiveDisplays()) {
      // A mirror shows the picture of the display it mirrors.
      if (CGDisplayMirrorsDisplay(display) != kCGNullDirectDisplay) continue;
      const CGRect bounds = CGDisplayBounds(display);
      CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display);
      if (!mode || bounds.size.width <= 0) {
        if (mode) CGDisplayModeRelease(mode);
        continue;
      }
      const size_t width = CGDisplayModeGetPixelWidth(mode);
      const size_t height = CGDisplayModeGetPixelHeight(mode);
      CGDisplayModeRelease(mode);
      const double scale = static_cast<double>(width) / bounds.size.width;
      monitors.push_back({std::to_string(display), DisplayName(display),
                          static_cast<int32_t>(std::lround(bounds.origin.x * scale)),
                          static_cast<int32_t>(std::lround(bounds.origin.y * scale)),
                          static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                          display == main});
    }
    std::stable_partition(monitors.begin(), monitors.end(),
                          [](const MonitorInfo& monitor) { return monitor.is_primary; });
    return monitors;
  }
}

std::optional<CGDirectDisplayID> ParseDisplayId(const std::string& id) {
  if (id.empty() || id.size() > 10 || !std::all_of(id.begin(), id.end(), ::isdigit)) {
    return std::nullopt;
  }
  const unsigned long long value = std::strtoull(id.c_str(), nullptr, 10);
  if (value == 0 || value > UINT32_MAX) return std::nullopt;
  return static_cast<CGDirectDisplayID>(value);
}

bool IsDisplayOnline(CGDirectDisplayID display) {
  CGDirectDisplayID displays[64];
  uint32_t count = 0;
  if (CGGetOnlineDisplayList(64, displays, &count) != kCGErrorSuccess) return true;  // Unknown.
  return std::find(displays, displays + count, display) != displays + count;
}

double PixelScaleAt(CGPoint point) {
  CGDirectDisplayID display = CGMainDisplayID();
  uint32_t count = 0;
  CGGetDisplaysWithPoint(point, 1, &display, &count);
  if (count == 0) display = CGMainDisplayID();
  const double scale = PixelScale(display);
  return scale > 0 ? scale : 1;
}

}  // namespace desktop_screen_recorder
