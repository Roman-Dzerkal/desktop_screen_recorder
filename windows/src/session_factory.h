#ifndef DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_

#include <memory>

#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates a session that records the primary monitor with Windows Graphics
// Capture into an H.264/MP4 file via Media Foundation.
// Throws RecorderErrorException.
std::unique_ptr<IRecordingSession> CreatePrimaryMonitorSession();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
