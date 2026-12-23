// The main thread runs the app (acceptance_app.h), the tests run on another
// one. With --child-window <title> <seconds> it only shows a titled window
// and exits after that time, so that a test can watch a window of another
// process go away.
#import <AppKit/AppKit.h>

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "acceptance_app.h"

@interface DSRMovingBarView : NSView
@property(nonatomic, strong) NSColor* background;
@end

@implementation DSRMovingBarView
- (void)drawRect:(NSRect)rect {
  [(self.background ?: [NSColor blackColor]) setFill];
  NSRectFill(self.bounds);
  const double now = std::chrono::duration<double>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
  const CGFloat width = self.bounds.size.width;
  const CGFloat x = std::fmod(now * width / 2, width);
  [[NSColor whiteColor] setFill];
  NSRectFill(NSMakeRect(x, 0, 40, self.bounds.size.height));
}
@end

namespace desktop_screen_recorder {
namespace test {
namespace {

NSWindow* g_test_window;
std::string g_program_path;

NSWindow* MakeWindow(NSRect frame, NSWindowStyleMask style, NSView* view) {
  NSWindow* window = [[NSWindow alloc] initWithContentRect:frame
                                                 styleMask:style
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
  window.releasedWhenClosed = NO;
  window.contentView = view;
  [window makeKeyAndOrderFront:nil];
  return window;
}

void Animate(NSView* view) {
  [NSTimer scheduledTimerWithTimeInterval:1.0 / 120
                                  repeats:YES
                                    block:^(NSTimer*) {
                                      view.needsDisplay = YES;
                                    }];
}

// Runs |work| on another thread while the main thread runs the app, then
// exits with its result.
int RunApp(void (^setup)(void), int (*work)(int, char**), int argc, char** argv) {
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    setup();
    [NSApp activateIgnoringOtherApps:YES];
    std::thread([work, argc, argv] {
      int code;
      @autoreleasepool {
        code = work(argc, argv);
      }
      fflush(stdout);
      dispatch_async(dispatch_get_main_queue(), ^{
        exit(code);
      });
    }).detach();
    [NSApp run];
  }
  return 0;
}

}  // namespace

NSWindow* TestWindow() { return g_test_window; }
const std::string& ProgramPath() { return g_program_path; }

}  // namespace test
}  // namespace desktop_screen_recorder

int main(int argc, char** argv) {
  using namespace desktop_screen_recorder::test;
  g_program_path = argv[0];
  if (argc == 4 && strcmp(argv[1], "--child-window") == 0) {
    NSString* title = @(argv[2]);
    return RunApp(
        ^{
          NSWindow* window = MakeWindow(NSMakeRect(700, 250, 400, 300), NSWindowStyleMaskTitled,
                                        [[DSRMovingBarView alloc] init]);
          window.title = title;
        },
        [](int, char** args) {
          std::this_thread::sleep_for(std::chrono::duration<double>(atof(args[3])));
          return 0;
        },
        argc, argv);
  }
  ::testing::InitGoogleTest(&argc, argv);
  return RunApp(
      ^{
        DSRMovingBarView* bar = [[DSRMovingBarView alloc] init];
        NSWindow* window =
            MakeWindow(NSMakeRect(200, 200, 800, 450), NSWindowStyleMaskBorderless, bar);
        window.level = NSFloatingWindowLevel;
        Animate(bar);
        DSRMovingBarView* titled_bar = [[DSRMovingBarView alloc] init];
        titled_bar.background = [NSColor colorWithSRGBRed:1 green:0 blue:0 alpha:1];
        g_test_window = MakeWindow(
            NSMakeRect(1050, 300, 501, 301),
            NSWindowStyleMaskTitled | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable,
            titled_bar);
        g_test_window.title = @(kTestWindowTitle);
        Animate(titled_bar);
      },
      [](int, char**) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));  // Let the windows appear.
        return RUN_ALL_TESTS();
      },
      argc, argv);
}
