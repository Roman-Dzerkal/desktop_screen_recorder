// Experiment: which windows should getWindows() list, and how to tell a
// minimized one? Prints what ScreenCaptureKit and CGWindowList say about the
// windows of all apps, then about a window of this process while it is
// normal, minimized and hidden (orderOut).
//
//   window_list_spike
#import <AppKit/AppKit.h>

#include <string>

#include "spike_utils.h"

namespace {

NSWindow* g_window;

void OnMain(void (^block)(void)) { dispatch_sync(dispatch_get_main_queue(), block); }

NSDictionary* CgInfo(CGWindowID window_id) {
  NSArray* list =
      CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionAll, kCGNullWindowID));
  for (NSDictionary* info in list) {
    if ([info[(id)kCGWindowNumber] unsignedIntValue] == window_id) return info;
  }
  return nil;
}

SCShareableContent* AllContent() {
  __block SCShareableContent* result = nil;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [SCShareableContent getShareableContentExcludingDesktopWindows:YES
                                             onScreenWindowsOnly:NO
                                               completionHandler:^(SCShareableContent* c, NSError*) {
                                                 result = c;
                                                 dispatch_semaphore_signal(done);
                                               }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  return result;
}

void Print(SCWindow* w) {
  NSDictionary* cg = CgInfo(w.windowID);
  printf("%6u layer %2ld onScreen %d active %d cgOnscreen %d alpha %.1f  %-28.28s  %-30.30s  "
         "%s pid %d\n",
         w.windowID, static_cast<long>(w.windowLayer), w.onScreen, w.active,
         [cg[(id)kCGWindowIsOnscreen] boolValue], [cg[(id)kCGWindowAlpha] doubleValue],
         w.owningApplication.applicationName.UTF8String ?: "-", w.title.UTF8String ?: "(nil)",
         NSStringFromRect(NSRectFromCGRect(w.frame)).UTF8String,
         w.owningApplication.processID);
}

void PrintOwn(const char* what) {
  SCShareableContent* content = AllContent();
  printf("--- own window, %s\n", what);
  for (SCWindow* w in content.windows) {
    if (w.owningApplication.processID == getpid()) Print(w);
  }
}

}  // namespace

int main() {
  return spike::RunApp(
      [] {
        g_window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(300, 300, 400, 300)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskMiniaturizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        g_window.releasedWhenClosed = NO;
        g_window.title = @"spike window";
        [g_window makeKeyAndOrderFront:nil];
      },
      []() -> int {
        sleep(1);
        SCShareableContent* content = AllContent();
        printf("--- all windows (onScreenWindowsOnly NO), %lu\n",
               static_cast<unsigned long>(content.windows.count));
        for (SCWindow* w in content.windows) {
          if (w.windowLayer == 0) Print(w);
        }
        PrintOwn("normal");
        OnMain(^{
          [g_window miniaturize:nil];
        });
        sleep(2);
        PrintOwn("minimized");
        OnMain(^{
          [g_window deminiaturize:nil];
        });
        sleep(2);
        OnMain(^{
          [g_window orderOut:nil];
        });
        sleep(1);
        PrintOwn("hidden");
        OnMain(^{
          [NSApp hide:nil];
        });
        sleep(1);
        PrintOwn("app hidden");
        return 0;
      });
}
