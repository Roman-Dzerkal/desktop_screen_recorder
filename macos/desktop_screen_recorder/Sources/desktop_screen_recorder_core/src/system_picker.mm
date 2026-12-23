#include "system_picker.h"

#include <utility>

namespace desktop_screen_recorder {

RememberingPicker::RememberingPicker(std::unique_ptr<ISystemPicker> picker,
                                     std::function<bool(SCContentFilter*)> still_capturable)
    : picker_(std::move(picker)), still_capturable_(std::move(still_capturable)) {}

SCContentFilter* RememberingPicker::Pick(bool reuse_selection) {
  if (reuse_selection) {
    SCContentFilter* remembered;
    {
      std::lock_guard lock(mutex_);
      remembered = remembered_;
    }
    if (remembered && still_capturable_(remembered)) return remembered;
  }
  SCContentFilter* filter = picker_->Pick();
  if (reuse_selection) {
    std::lock_guard lock(mutex_);
    remembered_ = filter;
  }
  return filter;
}

void RememberingPicker::Cancel() { picker_->Cancel(); }

}  // namespace desktop_screen_recorder
