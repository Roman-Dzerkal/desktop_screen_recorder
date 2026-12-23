#ifndef DESKTOP_SCREEN_RECORDER_WAYLAND_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_WAYLAND_SESSION_FACTORY_H_

#include <memory>

#include "capture_source.h"
#include "recording_session_interface.h"
#include "restore_token_store.h"
#include "screen_cast.h"
#include "session_builder.h"
#include "stream_source.h"

namespace desktop_screen_recorder {

// Creates sessions that record what the user chooses in the dialog of the
// system: an app in a Wayland session cannot choose a monitor or window.
class WaylandSessionFactory {
 public:
  WaylandSessionFactory(std::shared_ptr<IScreenCastPortal> portal,
                        std::shared_ptr<const IStreamSource> streams,
                        std::shared_ptr<IRestoreTokenStore> tokens, AudioSourceFactory audio);

  // Blocks while the dialog is open. Throws RecorderErrorException, e.g.
  // kSelectionCancelled, or kUnsupportedPlatform for a source with an id.
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options) const;

 private:
  std::unique_ptr<ICaptureSource> CreateCapture(const RecordingOptions& options,
                                                const MonitorTarget& target) const;
  std::unique_ptr<ICaptureSource> CreateCapture(const RecordingOptions& options,
                                                const WindowTarget& target) const;
  std::unique_ptr<ICaptureSource> CreateCapture(const RecordingOptions& options,
                                                const RegionTarget& target) const;
  std::unique_ptr<ICaptureSource> CreateCapture(const RecordingOptions& options,
                                                const SystemPickerTarget& target) const;

  std::shared_ptr<IScreenCastPortal> portal_;
  std::shared_ptr<const IStreamSource> streams_;
  std::shared_ptr<IRestoreTokenStore> tokens_;
  AudioSourceFactory audio_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WAYLAND_SESSION_FACTORY_H_
