#ifndef DESKTOP_SCREEN_RECORDER_X11_CAPTURE_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_X11_CAPTURE_FACTORY_H_

#include <memory>

#include "capture_factory.h"
#include "monitor_provider.h"

namespace desktop_screen_recorder {

// Captures a monitor, a window or a region of an X11 screen.
class X11CaptureFactory final : public ICaptureFactory {
 public:
  explicit X11CaptureFactory(std::shared_ptr<const IMonitorProvider> monitors);

  std::unique_ptr<ICaptureSource> Create(const CaptureTarget& target,
                                         const CaptureOptions& options) const override;

 private:
  std::unique_ptr<ICaptureSource> CreateFor(const MonitorTarget& target,
                                            const CaptureOptions& options) const;
  std::unique_ptr<ICaptureSource> CreateFor(const WindowTarget& target,
                                            const CaptureOptions& options) const;
  std::unique_ptr<ICaptureSource> CreateFor(const RegionTarget& target,
                                            const CaptureOptions& options) const;
  std::unique_ptr<ICaptureSource> CreateFor(const SystemPickerTarget& target,
                                            const CaptureOptions& options) const;

  std::shared_ptr<const IMonitorProvider> monitors_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_X11_CAPTURE_FACTORY_H_
