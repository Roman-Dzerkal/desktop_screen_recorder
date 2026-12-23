// A red window with the real cursor on it, for the cursor tests of
// recordings and screenshots.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_CURSOR_WINDOW_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_CURSOR_WINDOW_H_

#import <AppKit/AppKit.h>

#include "acceptance_app.h"
#include "acceptance_recorder.h"
#include "geometry.h"

namespace desktop_screen_recorder {
namespace test {

// A plain red window above the others with the cursor in its middle, while
// it lives; the cursor goes back where it was afterwards.
class CursorOnRedWindow {
 public:
  CursorOnRedWindow() {
    CGEventRef event = CGEventCreate(nullptr);
    saved_ = CGEventGetLocation(event);
    CFRelease(event);
    __block NSWindow* window;
    __block CGPoint center;
    __block FrameRect rect;
    OnMain(^{
      window = [[NSWindow alloc] initWithContentRect:NSMakeRect(300, 300, 300, 200)
                                           styleMask:NSWindowStyleMaskBorderless
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
      window.releasedWhenClosed = NO;
      window.level = NSStatusWindowLevel;
      window.backgroundColor = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
      [window orderFrontRegardless];
      const NSRect frame = window.frame;
      const CGFloat top = NSScreen.screens.firstObject.frame.size.height;
      const CGFloat scale = window.backingScaleFactor;
      // Global coordinates of CoreGraphics: points, origin at the top left.
      center = CGPointMake(NSMidX(frame), top - NSMidY(frame));
      // The arrow points up left from its tip: a small region there is
      // mostly arrow.
      rect = {static_cast<uint32_t>((center.x - 4) * scale),
              static_cast<uint32_t>((center.y - 4) * scale), static_cast<uint32_t>(40 * scale),
              static_cast<uint32_t>(40 * scale)};
    });
    window_ = window;
    rect_ = rect;
    center_ = center;
    MoveTo(center);
    Sleep(0.3);
  }
  ~CursorOnRedWindow() {
    CGWarpMouseCursorPosition(saved_);
    NSWindow* window = window_;
    OnMain(^{
      [window close];
    });
  }

  // 40x40 points at the cursor's tip, in pixels of the main display.
  FrameRect Rect() const { return rect_; }

  // Moves the cursor by a point and back for |seconds|: ScreenCaptureKit
  // sends a new frame (with the cursor) only when something changes.
  void Wiggle(double seconds) {
    for (int i = 0; i < seconds * 20; ++i) {
      MoveTo(CGPointMake(center_.x + (i % 2), center_.y));
      Sleep(0.05);
    }
    MoveTo(center_);
  }

 private:
  // A move event also shows a cursor that was hidden while typing.
  static void MoveTo(CGPoint point) {
    CGWarpMouseCursorPosition(point);
    CGEventRef move =
        CGEventCreateMouseEvent(nullptr, kCGEventMouseMoved, point, kCGMouseButtonLeft);
    CGEventPost(kCGHIDEventTap, move);
    CFRelease(move);
  }

  CGPoint saved_;
  CGPoint center_;
  NSWindow* window_;
  FrameRect rect_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_CURSOR_WINDOW_H_
