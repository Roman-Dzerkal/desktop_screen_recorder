#include "sck_content_planner.h"

#include <string>
#include <utility>
#include <variant>

#include "cg_monitor_provider.h"
#include "recorder_error.h"
#include "shareable_content.h"
#include "stream_configuration.h"
#include "window_list.h"

namespace desktop_screen_recorder {

namespace {

[[noreturn]] void ThrowMonitorNotFound(const std::string& id) {
  throw RecorderErrorException(ErrorCode::kMonitorNotFound,
                               "Monitor \"" + id +
                                   "\" was not found. It may have been disconnected; call "
                                   "getMonitors() again.");
}

// The display of a monitor, from ScreenCaptureKit.
SCDisplay* FindDisplay(const MonitorInfo& monitor) {
  const auto display_id = ParseDisplayId(monitor.id);
  if (!display_id) ThrowMonitorNotFound(monitor.id);
  for (SCDisplay* display in GetShareableContent().displays) {
    if (display.displayID == *display_id) return display;
  }
  ThrowMonitorNotFound(monitor.id);
}

double ScaleOf(SCContentFilter* filter) {
  return filter.pointPixelScale > 0 ? filter.pointPixelScale : 1;
}

ContentPlan DisplayPlan(SCDisplay* display, VideoSize size) {
  SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
  const CGDirectDisplayID id = display.displayID;
  // Reports the display closed when it is disconnected.
  return {filter, size, std::nullopt, ScaleOf(filter), [id] { return IsDisplayOnline(id); }};
}

class Planner {
 public:
  Planner(const IMonitorProvider& monitors, RememberingPicker& picker)
      : monitors_(monitors), picker_(picker) {}

  ContentPlan operator()(const MonitorTarget& target) const {
    const MonitorInfo monitor = ResolveMonitor(monitors_, target.monitor_id);
    return DisplayPlan(FindDisplay(monitor), {monitor.width, monitor.height});
  }

  ContentPlan operator()(const WindowTarget& target) const {
    SCWindow* window = nil;
    for (SCWindow* candidate in GetShareableContent().windows) {
      if (candidate.windowID == target.window) window = candidate;
    }
    if (!window) {
      throw RecorderErrorException(ErrorCode::kWindowNotFound,
                                   "Window " + std::to_string(target.window) +
                                       " was not found. It may have been closed; call "
                                       "getWindows() again.");
    }
    // It would give no picture until it is shown.
    if (!window.onScreen) {
      throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                   "The window is minimized, hidden or on another Space.");
    }
    SCContentFilter* filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
    const CGWindowID id = window.windowID;
    return {filter, FilterPixelSize(filter), std::nullopt, ScaleOf(filter),
            [id] { return IsWindowListed(id); }};
  }

  ContentPlan operator()(const RegionTarget& target) const {
    const MonitorInfo monitor = ResolveMonitor(monitors_, target.monitor_id);
    const FrameRect& rect = target.rect;
    // 64-bit sums: x + width must not wrap around.
    if (rect.width < 2 || rect.height < 2 ||
        uint64_t{rect.x} + rect.width > uint64_t{monitor.width} ||
        uint64_t{rect.y} + rect.height > uint64_t{monitor.height}) {
      throw RecorderErrorException(
          ErrorCode::kInvalidRegion,
          "The region " + std::to_string(rect.width) + "x" + std::to_string(rect.height) +
              " at (" + std::to_string(rect.x) + ", " + std::to_string(rect.y) +
              ") does not fit inside the monitor (" + std::to_string(monitor.width) + "x" +
              std::to_string(monitor.height) + ").");
    }
    ContentPlan plan = DisplayPlan(FindDisplay(monitor), {rect.width, rect.height});
    plan.region = rect;
    return plan;
  }

  ContentPlan operator()(const SystemPickerTarget& target) const {
    SCContentFilter* filter = picker_.Pick(target.reuse_selection);
    // The stream ends by itself when the content goes away.
    return {filter, FilterPixelSize(filter), std::nullopt, ScaleOf(filter), nullptr};
  }

 private:
  const IMonitorProvider& monitors_;
  RememberingPicker& picker_;
};

}  // namespace

CGRect ContentPlan::SourceRect(uint32_t width, uint32_t height) const {
  if (!region) return CGRectNull;
  return CGRectMake(region->x / scale, region->y / scale, width / scale, height / scale);
}

SckContentPlanner::SckContentPlanner(std::shared_ptr<const IMonitorProvider> monitors,
                                     std::shared_ptr<RememberingPicker> picker)
    : monitors_(std::move(monitors)), picker_(std::move(picker)) {}

ContentPlan SckContentPlanner::Plan(const CaptureTarget& target) const {
  return std::visit(Planner(*monitors_, *picker_), target);
}

}  // namespace desktop_screen_recorder
