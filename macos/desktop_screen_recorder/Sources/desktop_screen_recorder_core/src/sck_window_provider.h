#ifndef DESKTOP_SCREEN_RECORDER_SCK_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_SCK_WINDOW_PROVIDER_H_

#include <vector>

#include "window_provider.h"

namespace desktop_screen_recorder {

// The windows ScreenCaptureKit can capture, chosen and ordered by
// SelectWindows. The id is the CGWindowID; the process name is the name of
// the app's executable. Needs the Screen Recording permission (titles are
// hidden without it): throws RecorderErrorException(kPermissionDenied).
class SckWindowProvider final : public IWindowProvider {
 public:
  std::vector<WindowInfo> List() const override;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_WINDOW_PROVIDER_H_
