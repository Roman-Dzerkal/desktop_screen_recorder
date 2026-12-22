#ifndef DESKTOP_SCREEN_RECORDER_REGION_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_REGION_CAPTURE_H_

#include <memory>

#include "capture_source.h"

namespace desktop_screen_recorder {

// Shows only a rectangle of another capture source.
class RegionCapture final : public ICaptureSource {
 public:
  // |region| is relative to the content of |source|. Throws
  // RecorderErrorException(kInvalidRegion) if it does not fit inside.
  RegionCapture(std::unique_ptr<ICaptureSource> source, FrameRect region);

  VideoSize size() const override { return {region_.width, region_.height}; }

  // If the source shrinks, the part of the region that is left is shown.
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override { source_->Stop(); }

 private:
  std::unique_ptr<ICaptureSource> source_;
  const FrameRect region_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_REGION_CAPTURE_H_
