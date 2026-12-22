#include "session_factory.h"

#include "d3d11_device.h"
#include "mf_video_encoder.h"
#include "recording_session.h"
#include "resolution_policy.h"
#include "video_processor_scaler.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

MonitorSessionFactory::MonitorSessionFactory(
    std::shared_ptr<const IMonitorProvider> monitors)
    : monitors_(std::move(monitors)) {}

std::unique_ptr<IRecordingSession> MonitorSessionFactory::Create(
    const RecordingOptions& options) {
  const MonitorInfo monitor = ResolveMonitor(*monitors_, options.monitor_id);
  auto device = Device();
  // Software H.264 unless the caller opts in: the NVIDIA hardware encoder MFT
  // leaked ~7 OS handles per recording in the stress test, while the software
  // encoder leaks none. Software costs more CPU (about one core at 1080p60).
  auto capture = WgcCapture::ForItem(device, Item(monitor),
                                     CaptureOptions{options.show_cursor, options.show_border});
  auto processor = CreateProcessor(device, {capture->width(), capture->height()}, options);
  return std::make_unique<RecordingSession>(
      std::move(capture), std::make_unique<MfVideoEncoder>(device, options.hardware_encoder),
      device, std::move(processor));
}

std::unique_ptr<IFrameProcessor> MonitorSessionFactory::CreateProcessor(
    winrt::com_ptr<ID3D11Device> device, VideoSize capture, const RecordingOptions& options) {
  const VideoSize output = FitResolution(capture.width, capture.height, options.resolution);
  if (output.width == capture.width && output.height == capture.height) {
    return std::make_unique<PassthroughProcessor>(output);
  }
  return std::make_unique<VideoProcessorScaler>(std::move(device), output);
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
