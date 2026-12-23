#ifndef DESKTOP_SCREEN_RECORDER_X11_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_X11_SESSION_FACTORY_H_

#include <memory>

#include "capture_source.h"
#include "monitor_provider.h"
#include "recording_session_interface.h"
#include "session_builder.h"

namespace desktop_screen_recorder {

// Creates sessions that record an X11 monitor, window or region into an H.264/MP4 file.
class X11SessionFactory {
 public:
  X11SessionFactory(std::shared_ptr<const IMonitorProvider> monitors, AudioSourceFactory audio);

  // Throws RecorderErrorException, e.g. kMonitorNotFound, kWindowNotFound or
  // kInvalidRegion.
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

  std::shared_ptr<const IMonitorProvider> monitors_;
  AudioSourceFactory audio_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_SESSION_FACTORY_H_
