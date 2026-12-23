#include "sck_session_factory.h"

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <string>
#include <utility>
#include <variant>

#include "cg_monitor_provider.h"
#include "mac_recording_session.h"
#include "presence_watched_capture.h"
#include "sck_capture.h"
#include "shareable_content.h"
#include "stream_configuration.h"
#include "unsupported_backend.h"
#include "vt_video_encoder.h"

namespace desktop_screen_recorder {

namespace {

// What a target is recorded from.
struct CapturePlan {
  std::unique_ptr<ICaptureSource> capture;
  VideoSize size;  // Of the video.
};

[[noreturn]] void ThrowMonitorNotFound(const std::string& id) {
  throw RecorderErrorException(ErrorCode::kMonitorNotFound,
                               "Monitor \"" + id +
                                   "\" was not found. It may have been disconnected; call "
                                   "getMonitors() again.");
}

class Planner {
 public:
  Planner(const IMonitorProvider& monitors, const RecordingOptions& options)
      : monitors_(monitors), options_(options) {}

  CapturePlan operator()(const MonitorTarget& target) const {
    const MonitorInfo monitor = ResolveMonitor(monitors_, target.monitor_id);
    const auto display_id = ParseDisplayId(monitor.id);
    if (!display_id) ThrowMonitorNotFound(monitor.id);
    SCDisplay* display = nil;
    for (SCDisplay* candidate in GetShareableContent().displays) {
      if (candidate.displayID == *display_id) display = candidate;
    }
    if (!display) ThrowMonitorNotFound(monitor.id);

    const VideoSize size = VideoSizeFor({monitor.width, monitor.height}, options_.resolution);
    SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display
                                                      excludingWindows:@[]];
    auto capture = std::make_unique<SckCapture>(
        filter, MakeStreamConfiguration(size, options_.fps, options_.show_cursor));
    const CGDirectDisplayID id = *display_id;
    return {std::make_unique<PresenceWatchedCapture>(std::move(capture),
                                                     [id] { return IsDisplayOnline(id); }),
            size};
  }

  CapturePlan operator()(const WindowTarget&) const { ThrowUnsupported(); }
  CapturePlan operator()(const RegionTarget&) const { ThrowUnsupported(); }
  CapturePlan operator()(const SystemPickerTarget&) const { ThrowUnsupported(); }

 private:
  const IMonitorProvider& monitors_;
  const RecordingOptions& options_;
};

}  // namespace

SckSessionFactory::SckSessionFactory(std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<IRecordingSession> SckSessionFactory::Create(
    const RecordingOptions& options) const {
  @autoreleasepool {
    CapturePlan plan = std::visit(Planner(*monitors_, options), options.source);
    return std::make_unique<MacRecordingSession>(std::move(plan.capture),
                                                 std::make_unique<VtVideoEncoder>(), plan.size);
  }
}

}  // namespace desktop_screen_recorder
