#ifndef DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_

#include <memory>

#include "capture_planner.h"
#include "monitor_provider.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates sessions that record a capture target (a monitor, a window or a
// region of a monitor) with Windows Graphics Capture into an H.264/MP4 file
// via Media Foundation. Not thread-safe; the RecorderController calls it
// from its single executor thread.
class WgcSessionFactory {
 public:
  // Shares |planner| (its device and capture items) with other users such
  // as screenshots, which must run on the same thread.
  explicit WgcSessionFactory(std::shared_ptr<CapturePlanner> planner);
  explicit WgcSessionFactory(std::shared_ptr<const IMonitorProvider> monitors);

  // Records |options.source|. Throws RecorderErrorException, e.g.
  // kMonitorNotFound, kWindowNotFound or kInvalidRegion.
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options);

 private:
  std::shared_ptr<CapturePlanner> planner_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
