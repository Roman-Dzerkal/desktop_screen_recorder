#include "session_builder.h"

#include <utility>

#include "gst_frame_converter.h"
#include "linux_recording_session.h"
#include "openh264_encoder.h"

namespace desktop_screen_recorder {

void CheckRecordingOptions(const RecordingOptions& options) {
  if (options.audio) {
    throw RecorderErrorException(ErrorCode::kUnsupportedPlatform,
                                 "Recording audio is not implemented on Linux yet.");
  }
}

std::unique_ptr<IRecordingSession> BuildSession(std::unique_ptr<ICaptureSource> capture,
                                                const RecordingOptions& options) {
  const VideoSize source = capture->size();
  auto processor = std::make_unique<GstFrameConverter>(
      FitResolution(source.width, source.height, options.resolution));
  return std::make_unique<LinuxRecordingSession>(std::move(capture), std::move(processor),
                                                 std::make_unique<OpenH264Encoder>());
}

}  // namespace desktop_screen_recorder
