#include "sck_window_provider.h"

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <string>

#include "cg_monitor_provider.h"
#include "shareable_content.h"
#include "window_list.h"

namespace desktop_screen_recorder {

namespace {

std::string ProcessName(SCRunningApplication* app) {
  if (!app) return "";
  NSRunningApplication* running =
      [NSRunningApplication runningApplicationWithProcessIdentifier:app.processID];
  NSString* name = running.executableURL.lastPathComponent ?: app.applicationName;
  return name.UTF8String ?: "";
}

}  // namespace

std::vector<WindowInfo> SckWindowProvider::List() const {
  @autoreleasepool {
    SCShareableContent* content = GetShareableContent();
    std::vector<WindowCandidate> candidates;
    candidates.reserve(content.windows.count);
    for (SCWindow* window in content.windows) {
      candidates.push_back({window.windowID, window.windowLayer, window.title.UTF8String ?: "",
                            ProcessName(window.owningApplication), window.frame,
                            static_cast<bool>(window.onScreen)});
    }
    return SelectWindows(candidates, OnScreenWindowOrder(), PixelScaleAt);
  }
}

}  // namespace desktop_screen_recorder
