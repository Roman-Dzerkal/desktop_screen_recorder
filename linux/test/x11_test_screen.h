#ifndef DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_SCREEN_H_
#define DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_SCREEN_H_

#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <optional>
#include <string>

#include "src/display_server.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

// Changes the screen of a virtual X server (Xvfb -noreset).
class X11TestScreen {
 public:
  X11TestScreen() : display_(XOpenDisplay(nullptr)), root_(DefaultRootWindow(display_)) {}
  ~X11TestScreen() { XCloseDisplay(display_); }

  uint32_t width() const { return static_cast<uint32_t>(DisplayWidth(display_, 0)); }
  uint32_t height() const { return static_cast<uint32_t>(DisplayHeight(display_, 0)); }

  void Fill(FrameRect rect, Rgb color) {
    const GC gc = XCreateGC(display_, root_, 0, nullptr);
    XSetSubwindowMode(display_, gc, IncludeInferiors);
    XSetForeground(display_, gc,
                   static_cast<unsigned long>(color.r << 16 | color.g << 8 | color.b));
    XFillRectangle(display_, root_, gc, static_cast<int>(rect.x), static_cast<int>(rect.y),
                   rect.width, rect.height);
    XFreeGC(display_, gc);
    XSync(display_, False);
  }
  void Fill(Rgb color) { Fill({0, 0, width(), height()}, color); }

  // Between these calls no other client sees the screen: several changes
  // appear at once.
  void Lock() { XGrabServer(display_); }
  void Unlock() {
    XUngrabServer(display_);
    XSync(display_, False);
  }

  void MovePointer(int x, int y) {
    XWarpPointer(display_, None, root_, 0, 0, 0, 0, x, y);
    XSync(display_, False);
  }

  // Adds or moves a monitor that covers a part of the screen.
  void SetMonitor(const std::string& name, FrameRect rect, bool primary = false) {
    XRRMonitorInfo* monitor = XRRAllocateMonitor(display_, 0);
    monitor->name = XInternAtom(display_, name.c_str(), False);
    monitor->primary = primary;
    monitor->x = static_cast<int>(rect.x);
    monitor->y = static_cast<int>(rect.y);
    monitor->width = static_cast<int>(rect.width);
    monitor->height = static_cast<int>(rect.height);
    monitor->mwidth = monitor->mheight = 100;
    // Other clients must not see that the old one is gone in between.
    XGrabServer(display_);
    if (HasMonitor(monitor->name)) XRRDeleteMonitor(display_, root_, monitor->name);
    XRRSetMonitor(display_, root_, monitor);
    XUngrabServer(display_);
    XRRFreeMonitors(monitor);
    XSync(display_, False);
  }

  // Does nothing if there is no such monitor.
  void RemoveMonitor(const std::string& name) {
    const Atom atom = XInternAtom(display_, name.c_str(), False);
    if (HasMonitor(atom)) XRRDeleteMonitor(display_, root_, atom);
    XSync(display_, False);
  }

 private:
  bool HasMonitor(Atom name) {
    int count = 0;
    XRRMonitorInfo* monitors = XRRGetMonitors(display_, root_, True, &count);
    bool found = false;
    for (int i = 0; i < count; ++i) found |= monitors[i].name == name;
    XRRFreeMonitors(monitors);
    return found;
  }

  Display* display_;
  Window root_;
};

// For tests that draw on the screen: only on a virtual one, which
// DSR_TEST_XVFB=1 confirms.
class X11Test : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("DSR_TEST_XVFB")) {
      GTEST_SKIP() << "Run linux/test/run_tests.sh to use a virtual screen.";
    }
    ASSERT_EQ(DisplayServerFor(std::getenv("WAYLAND_DISPLAY")), DisplayServer::kX11);
    screen_.emplace();
  }

  std::optional<X11TestScreen> screen_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_SCREEN_H_
