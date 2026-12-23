#ifndef DESKTOP_SCREEN_RECORDER_CG_MONITOR_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_CG_MONITOR_PROVIDER_H_

#include <CoreGraphics/CoreGraphics.h>

#include <optional>
#include <string>
#include <vector>

#include "monitor_provider.h"

namespace desktop_screen_recorder {

// The active displays from CoreGraphics, the main one (with the menu bar)
// first; a mirror shows up once. The id is the CGDirectDisplayID in decimal.
// Sizes are pixels of the current display mode; positions are the display's
// origin in the global coordinate space (points, origin at the top left of
// the main display) times its scale, so they are pixels for one scale.
// Names come from NSScreen, which belongs to the main thread: elsewhere they
// are empty. Needs no permission.
class CgMonitorProvider final : public IMonitorProvider {
 public:
  std::vector<MonitorInfo> List() const override;
};

// The display of a monitor id; empty if the id is not one.
std::optional<CGDirectDisplayID> ParseDisplayId(const std::string& id);

// Whether the display is connected; also while it sleeps, so that a
// recording goes on when the screen turns off.
bool IsDisplayOnline(CGDirectDisplayID display);

// Pixels per point of the display at |point| (global coordinates, points),
// or of the main display if there is none there; 1 if unknown.
double PixelScaleAt(CGPoint point);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CG_MONITOR_PROVIDER_H_
