#include "sck_session_factory.h"

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <string>
#include <utility>
#include <variant>

#include "av_audio_file_writer.h"
#include "cg_monitor_provider.h"
#include "mac_recording_session.h"
#include "presence_watched_capture.h"
#include "sck_capture.h"
#include "shareable_content.h"
#include "stream_configuration.h"
#include "vt_video_encoder.h"
#include "window_list.h"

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

// The display of a monitor, from ScreenCaptureKit.
SCDisplay* FindDisplay(const MonitorInfo& monitor) {
  const auto display_id = ParseDisplayId(monitor.id);
  if (!display_id) ThrowMonitorNotFound(monitor.id);
  for (SCDisplay* display in GetShareableContent().displays) {
    if (display.displayID == *display_id) return display;
  }
  ThrowMonitorNotFound(monitor.id);
}

// Reports the display closed when it is disconnected.
std::unique_ptr<ICaptureSource> WatchDisplay(std::unique_ptr<ICaptureSource> capture,
                                             CGDirectDisplayID display) {
  return std::make_unique<PresenceWatchedCapture>(std::move(capture),
                                                  [display] { return IsDisplayOnline(display); });
}

class Planner {
 public:
  Planner(const IMonitorProvider& monitors, RememberingPicker& picker,
          const RecordingOptions& options)
      : monitors_(monitors), picker_(picker), options_(options) {}

  CapturePlan operator()(const MonitorTarget& target) const {
    const MonitorInfo monitor = ResolveMonitor(monitors_, target.monitor_id);
    SCDisplay* display = FindDisplay(monitor);
    const VideoSize size = VideoSizeFor({monitor.width, monitor.height}, options_.resolution);
    SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display
                                                      excludingWindows:@[]];
    return {WatchDisplay(Capture(filter, size), display.displayID), size};
  }

  CapturePlan operator()(const WindowTarget& target) const {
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
    // Fixed at the start: a resized window is fitted in with black bars.
    const VideoSize size = VideoSizeFor(FilterPixelSize(filter), options_.resolution);
    const CGWindowID id = window.windowID;
    return {std::make_unique<PresenceWatchedCapture>(Capture(filter, size),
                                                     [id] { return IsWindowListed(id); }),
            size};
  }

  CapturePlan operator()(const RegionTarget& target) const {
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
    SCDisplay* display = FindDisplay(monitor);
    SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display
                                                      excludingWindows:@[]];
    // An odd row or column is cut off, not scaled away (as on Linux).
    const uint32_t width = rect.width & ~1u;
    const uint32_t height = rect.height & ~1u;
    const double scale = filter.pointPixelScale > 0 ? filter.pointPixelScale : 1;
    const CGRect source = CGRectMake(rect.x / scale, rect.y / scale, width / scale, height / scale);
    const VideoSize size = VideoSizeFor({width, height}, options_.resolution);
    return {WatchDisplay(Capture(filter, size, source), display.displayID), size};
  }

  CapturePlan operator()(const SystemPickerTarget& target) const {
    SCContentFilter* filter = picker_.Pick(target.reuse_selection);
    const VideoSize size = VideoSizeFor(FilterPixelSize(filter), options_.resolution);
    // The stream ends by itself when the content goes away.
    return {Capture(filter, size), size};
  }

 private:
  std::unique_ptr<ICaptureSource> Capture(SCContentFilter* filter, VideoSize size,
                                          CGRect source = CGRectNull) const {
    return std::make_unique<SckCapture>(
        filter, MakeStreamConfiguration(size, options_.fps, options_.show_cursor, source));
  }

  const IMonitorProvider& monitors_;
  RememberingPicker& picker_;
  const RecordingOptions& options_;
};


SessionAudio BuildAudio(const RecordingOptions& options,
                        const SckSessionFactory::AudioSourceFactory& sources) {
  SessionAudio audio;
  if (!options.audio) return audio;
  const std::string& path = options.audio->separate_audio_path;
  if (!path.empty()) audio.file = CreateAudioFileWriter(path);
  audio.recorder = std::make_unique<AudioRecorder>(sources(*options.audio));
  return audio;
}

}  // namespace

SckSessionFactory::SckSessionFactory(std::shared_ptr<const IMonitorProvider> monitors,
                                     std::shared_ptr<RememberingPicker> picker,
                                     AudioSourceFactory audio)
    : monitors_(std::move(monitors)), picker_(std::move(picker)), audio_(std::move(audio)) {}

std::unique_ptr<IRecordingSession> SckSessionFactory::Create(
    const RecordingOptions& options) const {
  @autoreleasepool {
    // The audio first: a missing microphone must not cost the user a choice
    // in the system picker.
    SessionAudio audio = BuildAudio(options, audio_);
    CapturePlan plan = std::visit(Planner(*monitors_, *picker_, options), options.source);
    return std::make_unique<MacRecordingSession>(std::move(plan.capture),
                                                 std::make_unique<VtVideoEncoder>(), plan.size,
                                                 std::move(audio));
  }
}

}  // namespace desktop_screen_recorder
