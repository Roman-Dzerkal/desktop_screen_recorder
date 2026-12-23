#ifndef DESKTOP_SCREEN_RECORDER_SCREEN_CAST_PORTAL_H_
#define DESKTOP_SCREEN_RECORDER_SCREEN_CAST_PORTAL_H_

#include <gio/gio.h>

#include <memory>

#include "screen_cast.h"

namespace desktop_screen_recorder {

// The ScreenCast portal of xdg-desktop-portal, over D-Bus.
class ScreenCastPortal final : public IScreenCastPortal {
 public:
  // Uses the session bus unless |bus| is given.
  explicit ScreenCastPortal(GDBusConnection* bus = nullptr);
  ~ScreenCastPortal() override;

  ScreenCastPortal(const ScreenCastPortal&) = delete;
  ScreenCastPortal& operator=(const ScreenCastPortal&) = delete;

  std::unique_ptr<IScreenCastSession> Open(const ScreenCastRequest& request) override;
  void Cancel() override;

 private:
  GDBusConnection* bus_;  // Null until the first Open().
  GCancellable* cancellable_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREEN_CAST_PORTAL_H_
