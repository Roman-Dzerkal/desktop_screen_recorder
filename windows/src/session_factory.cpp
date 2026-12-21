#include "session_factory.h"

#include "d3d11_device.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

std::unique_ptr<IRecordingSession> PrimaryMonitorSessionFactory::Create() {
  auto device = Device();
  // Software H.264 by default: the NVIDIA hardware encoder MFT leaked ~7 OS
  // handles per recording in the 100-recording stress test, while the
  // software encoder leaks none. It costs more CPU (about one core at
  // 1080p60), so hardware encoding should come back as an opt-in.
  return std::make_unique<RecordingSession>(
      WgcCapture::ForItem(device, Item()),
      std::make_unique<MfVideoEncoder>(device, /*allow_hardware=*/false), device);
}

winrt::com_ptr<ID3D11Device> PrimaryMonitorSessionFactory::Device() {
  // Recreate after a GPU reset or driver update ("device removed").
  if (!device_ || device_->GetDeviceRemovedReason() != S_OK) {
    device_ = CreateD3D11Device();
  }
  return device_;
}

winrt::Windows::Graphics::Capture::GraphicsCaptureItem
PrimaryMonitorSessionFactory::Item() {
  // A different handle means the primary monitor or display layout changed.
  const HMONITOR monitor = WgcCapture::PrimaryMonitor();
  if (!item_ || monitor != monitor_) {
    item_ = WgcCapture::CreateItemForMonitor(monitor);
    monitor_ = monitor;
  }
  return item_;
}

}  // namespace desktop_screen_recorder
