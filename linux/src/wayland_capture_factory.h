#ifndef DESKTOP_SCREEN_RECORDER_WAYLAND_CAPTURE_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_WAYLAND_CAPTURE_FACTORY_H_

#include <memory>

#include "capture_factory.h"
#include "restore_token_store.h"
#include "screen_cast.h"
#include "stream_source.h"

namespace desktop_screen_recorder {

// Captures what the user chooses in the dialog of the system: an app in a
// Wayland session cannot choose a monitor or window. A source with an id is
// kUnsupportedPlatform.
class WaylandCaptureFactory final : public ICaptureFactory {
 public:
  WaylandCaptureFactory(std::shared_ptr<IScreenCastPortal> portal,
                        std::shared_ptr<const IStreamSource> streams,
                        std::shared_ptr<IRestoreTokenStore> tokens);

  // Blocks while the dialog is open.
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

  std::shared_ptr<IScreenCastPortal> portal_;
  std::shared_ptr<const IStreamSource> streams_;
  std::shared_ptr<IRestoreTokenStore> tokens_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WAYLAND_CAPTURE_FACTORY_H_
