#ifndef DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_WINDOW_H_
#define DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_WINDOW_H_

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <string>
#include <vector>

#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

// A window of a single color. The X server repaints it itself.
class X11TestWindow {
 public:
  X11TestWindow(int x, int y, uint32_t width, uint32_t height, Rgb color,
                const std::string& title = "Test")
      : display_(XOpenDisplay(nullptr)),
        window_(XCreateSimpleWindow(display_, DefaultRootWindow(display_), x, y, width, height, 0,
                                    0, Pixel(color))) {
    XStoreName(display_, window_, title.c_str());
    XSizeHints hints{};  // A window manager then keeps the position.
    hints.flags = USPosition | USSize;
    XSetWMNormalHints(display_, window_, &hints);
    Show();
  }
  ~X11TestWindow() {
    Close();
    XCloseDisplay(display_);
  }

  Window id() const { return window_; }

  void Show() {
    XMapRaised(display_, window_);
    XSync(display_, False);
  }
  void Hide() {
    XUnmapWindow(display_, window_);
    XSync(display_, False);
  }
  void Minimize() {  // Asks the window manager.
    XIconifyWindow(display_, window_, 0);
    XSync(display_, False);
  }
  void Resize(uint32_t width, uint32_t height) {
    XResizeWindow(display_, window_, width, height);
    XSync(display_, False);
  }
  void SetColor(Rgb color) {
    XSetWindowBackground(display_, window_, Pixel(color));
    XClearWindow(display_, window_);
    XSync(display_, False);
  }
  void Fill(FrameRect rect, Rgb color) {
    const GC gc = XCreateGC(display_, window_, 0, nullptr);
    XSetForeground(display_, gc, Pixel(color));
    XFillRectangle(display_, window_, gc, static_cast<int>(rect.x), static_cast<int>(rect.y),
                   rect.width, rect.height);
    XFreeGC(display_, gc);
    XSync(display_, False);
  }
  void Close() {
    if (window_ == None) return;
    XDestroyWindow(display_, window_);
    XSync(display_, False);
    window_ = None;
  }

  void Focus() {
    XSetInputFocus(display_, window_, RevertToPointerRoot, CurrentTime);
    XSync(display_, False);
  }
  bool HasFocus() {
    Window focus = None;
    int revert = 0;
    XGetInputFocus(display_, &focus, &revert);
    return focus == window_;
  }

  void SetNumbers(const char* property, const std::vector<unsigned long>& values,
                  Atom type = XA_CARDINAL) {
    Set(window_, property, values, type);
  }
  void SetAtoms(const char* property, const std::string& value) {
    Set(window_, property, {XInternAtom(display_, value.c_str(), False)}, XA_ATOM);
  }
  void SetText(const char* property, const char* type, const std::string& text) {
    XChangeProperty(display_, window_, XInternAtom(display_, property, False),
                    XInternAtom(display_, type, False), 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(text.data()),
                    static_cast<int>(text.size()));
    XSync(display_, False);
  }

  // What a window manager writes on the root window.
  void SetOnRoot(const char* property, const std::vector<unsigned long>& values, Atom type) {
    Set(DefaultRootWindow(display_), property, values, type);
  }
  void DeleteOnRoot(const char* property) {
    XDeleteProperty(display_, DefaultRootWindow(display_), XInternAtom(display_, property, False));
    XSync(display_, False);
  }

 private:
  static unsigned long Pixel(Rgb color) {
    return static_cast<unsigned long>(color.r << 16 | color.g << 8 | color.b);
  }
  void Set(Window window, const char* property, const std::vector<unsigned long>& values,
           Atom type) {
    XChangeProperty(display_, window, XInternAtom(display_, property, False), type, 32,
                    PropModeReplace, reinterpret_cast<const unsigned char*>(values.data()),
                    static_cast<int>(values.size()));
    XSync(display_, False);
  }

  Display* display_;
  Window window_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_X11_TEST_WINDOW_H_
