#include "session_factory.h"

#include "mf_video_encoder.h"
#include "recording_session.h"

namespace desktop_screen_recorder {

WgcSessionFactory::WgcSessionFactory(std::shared_ptr<CapturePlanner> planner)
    : planner_(std::move(planner)) {}

WgcSessionFactory::WgcSessionFactory(std::shared_ptr<const IMonitorProvider> monitors)
    : planner_(std::make_shared<CapturePlanner>(std::move(monitors))) {}

std::unique_ptr<IRecordingSession> WgcSessionFactory::Create(const RecordingOptions& options) {
  auto device = planner_->Device();
  CapturePlan plan =
      planner_->Plan(options.source, CaptureOptions{options.show_cursor, options.show_border});
  auto processor = CreateFrameProcessor(device, plan, options.resolution);
  // Software H.264 unless the caller opts in: the NVIDIA hardware encoder MFT
  // leaked ~7 OS handles per recording in the stress test, while the software
  // encoder leaks none. Software costs more CPU (about one core at 1080p60).
  return std::make_unique<RecordingSession>(
      std::move(plan.capture), std::make_unique<MfVideoEncoder>(device, options.hardware_encoder),
      device, std::move(processor));
}

}  // namespace desktop_screen_recorder
