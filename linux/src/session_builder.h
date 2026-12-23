#ifndef DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_

#include <memory>

#include "capture_source.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Throws RecorderErrorException if |options| ask for something that is not
// implemented on Linux yet. Call it before the capture is created.
void CheckRecordingOptions(const RecordingOptions& options);

// A session that records |capture| into an H.264/MP4 file.
std::unique_ptr<IRecordingSession> BuildSession(std::unique_ptr<ICaptureSource> capture,
                                                const RecordingOptions& options);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_BUILDER_H_
