#include "window_list.h"

#import <Foundation/Foundation.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace desktop_screen_recorder {

namespace {

std::vector<CGWindowID> WindowIds(CGWindowListOption option) {
  std::vector<CGWindowID> ids;
  @autoreleasepool {
    NSArray* list = CFBridgingRelease(CGWindowListCopyWindowInfo(option, kCGNullWindowID));
    ids.reserve(list.count);
    for (NSDictionary* info in list) {
      ids.push_back([info[(__bridge NSString*)kCGWindowNumber] unsignedIntValue]);
    }
  }
  return ids;
}

}  // namespace

std::vector<WindowInfo> SelectWindows(const std::vector<WindowCandidate>& candidates,
                                      const std::vector<CGWindowID>& front_to_back,
                                      const std::function<double(CGPoint)>& pixel_scale_at) {
  std::unordered_map<CGWindowID, size_t> rank;
  for (size_t i = 0; i < front_to_back.size(); ++i) rank.emplace(front_to_back[i], i);
  auto rank_of = [&](const WindowCandidate& window) {
    if (!window.on_screen) return front_to_back.size() + 1;
    const auto it = rank.find(window.id);
    return it == rank.end() ? front_to_back.size() : it->second;
  };

  std::vector<const WindowCandidate*> chosen;
  for (const WindowCandidate& window : candidates) {
    if (window.layer != 0 || window.title.empty() || window.frame.size.width < 2 ||
        window.frame.size.height < 2) {
      continue;
    }
    chosen.push_back(&window);
  }
  std::stable_sort(chosen.begin(), chosen.end(), [&](const auto* a, const auto* b) {
    const size_t rank_a = rank_of(*a);
    const size_t rank_b = rank_of(*b);
    return rank_a != rank_b ? rank_a < rank_b : a->id < b->id;
  });

  std::vector<WindowInfo> windows;
  windows.reserve(chosen.size());
  for (const WindowCandidate* window : chosen) {
    const CGRect frame = window->frame;
    const double scale =
        pixel_scale_at(CGPointMake(CGRectGetMidX(frame), CGRectGetMidY(frame)));
    windows.push_back({window->id, window->title, window->process_name,
                       static_cast<int32_t>(std::lround(frame.origin.x * scale)),
                       static_cast<int32_t>(std::lround(frame.origin.y * scale)),
                       static_cast<uint32_t>(std::lround(frame.size.width * scale)),
                       static_cast<uint32_t>(std::lround(frame.size.height * scale)),
                       !window->on_screen});
  }
  return windows;
}

std::vector<CGWindowID> OnScreenWindowOrder() {
  return WindowIds(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements);
}

bool IsWindowListed(CGWindowID window) {
  const auto ids = WindowIds(kCGWindowListOptionAll);
  return std::find(ids.begin(), ids.end(), window) != ids.end();
}

}  // namespace desktop_screen_recorder
