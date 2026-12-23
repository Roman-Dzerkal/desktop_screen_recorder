#ifndef DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_

#include <memory>

#include "monitor_provider.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Builds a recording of a capture target: a ScreenCaptureKit stream that
// delivers frames of the video size, VideoToolbox and a MacRecordingSession.
// Runs on the controller's executor thread.
class SckSessionFactory {
 public:
  explicit SckSessionFactory(std::shared_ptr<const IMonitorProvider> monitors);

  // Throws RecorderErrorException: kMonitorNotFound, kPermissionDenied,
  // kUnsupportedPlatform for targets that are not implemented yet.
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options) const;

 private:
  std::shared_ptr<const IMonitorProvider> monitors_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_SESSION_FACTORY_H_
