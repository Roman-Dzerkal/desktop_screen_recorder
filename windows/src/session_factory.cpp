#include "session_factory.h"

#include "d3d11_device.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

MonitorSessionFactory::MonitorSessionFactory(
    std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<IRecordingSession> MonitorSessionFactory::Create(
    const RecordingOptions& options) {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, options.monitor_id);
  auto device = Device();
  // Software H.264 by default: the NVIDIA hardware encoder MFT leaked ~7 OS
  // handles per recording in the 100-recording stress test, while the
  // software encoder leaks none. It costs more CPU (about one core at
  // 1080p60), so hardware encoding should come back as an opt-in.
  return std::make_unique<RecordingSession>(
      WgcCapture::ForItem(device, Item(monitor),
                          CaptureOptions{options.show_cursor, options.show_border}),
      std::make_unique<MfVideoEncoder>(device, /*allow_hardware=*/false), device);
}

winrt::com_ptr<ID3D11Device> MonitorSessionFactory::Device() {
  // Recreate after a GPU reset or driver update ("device removed").
  if (!device_ || device_->GetDeviceRemovedReason() != S_OK) {
    device_ = CreateD3D11Device();
  }
  return device_;
}

winrt::Windows::Graphics::Capture::GraphicsCaptureItem MonitorSessionFactory::Item(
    const MonitorInfo& monitor) {
  // A different handle for the same device name means the display layout
  // changed and the old item may capture nothing.
  auto it = items_.find(monitor.id);
  if (it == items_.end() || it->second.monitor != monitor.handle) {
    auto item = WgcCapture::CreateItemForMonitor(monitor.handle);
    it = items_.insert_or_assign(monitor.id, CachedItem{monitor.handle, item}).first;
  }
  return it->second.item;
}

}  // namespace desktop_screen_recorder
