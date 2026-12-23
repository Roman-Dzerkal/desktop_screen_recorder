#ifndef DESKTOP_SCREEN_RECORDER_SCK_CONTENT_PLANNER_H_
#define DESKTOP_SCREEN_RECORDER_SCK_CONTENT_PLANNER_H_

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <functional>
#include <memory>
#include <optional>

#include "capture_target.h"
#include "geometry.h"
#include "monitor_provider.h"
#include "system_picker.h"

namespace desktop_screen_recorder {

// What ScreenCaptureKit captures for a target, shared by recordings and
// screenshots.
struct ContentPlan {
  SCContentFilter* filter = nil;
  VideoSize size;  // Pixels of the content (a region keeps an odd size).
  // A region: its place on the display, in pixels.
  std::optional<FrameRect> region;
  double scale = 1;  // Pixels per point of |filter|.
  // Whether the content is still there; empty where the stream itself tells
  // (the system picker).
  std::function<bool()> present;

  // SCStreamConfiguration.sourceRect for |width| x |height| pixels of the
  // region from its top-left corner; CGRectNull without a region.
  CGRect SourceRect(uint32_t width, uint32_t height) const;
};

// Turns a capture target into a ContentPlan. Runs on the controller's
// executor thread (the picker waits there).
class SckContentPlanner {
 public:
  SckContentPlanner(std::shared_ptr<const IMonitorProvider> monitors,
                    std::shared_ptr<RememberingPicker> picker);

  // Throws RecorderErrorException: kMonitorNotFound, kWindowNotFound,
  // kInvalidRegion, kCaptureUnavailable (a minimized or hidden window),
  // kSelectionCancelled, kPermissionDenied.
  ContentPlan Plan(const CaptureTarget& target) const;

 private:
  std::shared_ptr<const IMonitorProvider> monitors_;
  std::shared_ptr<RememberingPicker> picker_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_CONTENT_PLANNER_H_
