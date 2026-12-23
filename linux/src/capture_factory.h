#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_FACTORY_H_

#include <cstdint>
#include <memory>

#include "capture_source.h"
#include "capture_target.h"

namespace desktop_screen_recorder {

struct CaptureOptions {
  bool show_cursor = true;
  uint32_t fps = 30;  // How often to look at a source that does not tell when it changes.
};

// Creates the capture of what a recording or a screenshot shows.
class ICaptureFactory {
 public:
  virtual ~ICaptureFactory() = default;

  // Can block while the user chooses. Throws RecorderErrorException, e.g.
  // kMonitorNotFound, kWindowNotFound, kInvalidRegion or kSelectionCancelled.
  virtual std::unique_ptr<ICaptureSource> Create(const CaptureTarget& target,
                                                 const CaptureOptions& options) const = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_FACTORY_H_
