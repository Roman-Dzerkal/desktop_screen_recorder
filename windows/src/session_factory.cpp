#include "session_factory.h"

#include "d3d11_device.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

std::unique_ptr<IRecordingSession> CreatePrimaryMonitorSession() {
  auto device = CreateD3D11Device();
  return std::make_unique<RecordingSession>(
      WgcCapture::ForPrimaryMonitor(device),
      std::make_unique<MfVideoEncoder>(device), device);
}

}  // namespace desktop_screen_recorder
