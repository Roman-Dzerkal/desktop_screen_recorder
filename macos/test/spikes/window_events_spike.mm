// Experiment: what does a ScreenCaptureKit window stream deliver when the
// window is resized, minimized, restored, moved off screen and closed? Does
// the stream stop by itself when the window is closed, and with which error?
//
//   window_events_spike
#import <AppKit/AppKit.h>

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "spike_capture.h"
#include "spike_utils.h"

@interface EventCapture : SpikeCapture
@end

@implementation EventCapture {
  CGRect _lastRect;
  long _lastStatus;
}
- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type {
  [super stream:stream didOutputSampleBuffer:sampleBuffer ofType:type];
  NSArray* attachmentsArray =
      (__bridge NSArray*)CMSampleBufferGetSampleAttachmentsArray(sampleBuffer, false);
  NSDictionary* attachments = attachmentsArray.firstObject;
  const long status = [attachments[SCStreamFrameInfoStatus] longValue];
  CGRect rect = CGRectZero;
  CGRectMakeWithDictionaryRepresentation(
      (__bridge CFDictionaryRef)attachments[SCStreamFrameInfoContentRect], &rect);
  if (status != _lastStatus || !CGRectEqualToRect(rect, _lastRect)) {
    CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sampleBuffer);
    printf("  %.2f frame status %ld (0 complete, 1 idle, 2 blank, 3 suspended, 4 started, 5 "
           "stopped), content %s, buffer %zux%zu, content scale %.2f\n",
           spike::HostNow(), status, NSStringFromRect(NSRectFromCGRect(rect)).UTF8String,
           pixels ? CVPixelBufferGetWidth(pixels) : 0, pixels ? CVPixelBufferGetHeight(pixels) : 0,
           [attachments[SCStreamFrameInfoContentScale] doubleValue]);
    _lastStatus = status;
    _lastRect = rect;
  }
}
@end

namespace {

NSWindow* g_window;

void OnMain(void (^block)(void)) { dispatch_sync(dispatch_get_main_queue(), block); }

// Whether the window server still has the window, on screen or not.
bool WindowListed(CGWindowID window_id) {
  NSArray* list = CFBridgingRelease(CGWindowListCopyWindowInfo(kCGWindowListOptionAll, kCGNullWindowID));
  for (NSDictionary* info in list) {
    if ([info[(id)kCGWindowNumber] unsignedIntValue] == window_id) return true;
  }
  return false;
}

// Whether ScreenCaptureKit still lists the window, minimized windows included.
bool ShareableWindow(CGWindowID window_id) {
  __block bool found = false;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [SCShareableContent getShareableContentExcludingDesktopWindows:YES
                                             onScreenWindowsOnly:NO
                                               completionHandler:^(SCShareableContent* c, NSError*) {
                                                 found = spike::FindWindow(c, window_id) != nil;
                                                 dispatch_semaphore_signal(done);
                                               }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  return found;
}

// A window of another process that is closed after 3 s; the process exits
// after 6 s.
int RunChild() {
  return spike::RunApp(
      [] {
        g_window = [[NSWindow alloc] initWithContentRect:NSMakeRect(500, 200, 400, 300)
                                               styleMask:NSWindowStyleMaskTitled
                                                 backing:NSBackingStoreBuffered
                                                   defer:NO];
        g_window.title = @"child window";
        [g_window makeKeyAndOrderFront:nil];
      },
      []() -> int {
        sleep(3);
        OnMain(^{
          [g_window close];  // Released when closed, as in most apps.
          g_window = nil;
        });
        sleep(3);
        return 0;
      });
}

void WatchChildWindow(const char* self_path) {
  pid_t child = 0;
  char* child_argv[] = {const_cast<char*>(self_path), const_cast<char*>("child"), nullptr};
  if (posix_spawn(&child, self_path, nullptr, nullptr, child_argv, nullptr) != 0) {
    printf("spawn failed\n");
    return;
  }
  usleep(1500000);
  SCShareableContent* content = spike::GetShareableContent(nullptr);
  SCWindow* window = nil;
  for (SCWindow* w in content.windows) {
    if (w.owningApplication.processID == child) window = w;
  }
  if (!window) {
    printf("child window not found\n");
    kill(child, SIGKILL);
    return;
  }
  printf("--- child %d window %u: closed after ~3 s, process exits after ~6 s\n", child,
         window.windowID);
  SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
  config.width = 400;
  config.height = 300;
  config.minimumFrameInterval = CMTimeMake(1, 30);
  EventCapture* capture = [[EventCapture alloc] init];
  [capture startWithFilter:[[SCContentFilter alloc] initWithDesktopIndependentWindow:window]
             configuration:config];
  bool exited = false;
  for (int i = 0; i < 16; ++i) {
    usleep(500000);
    if (!exited) exited = waitpid(child, nullptr, WNOHANG) == child;
    printf("%.2f child exited %d, CGWindowList(all) %d, SCShareableContent(all) %d, stream "
           "error %s\n",
           spike::HostNow(), exited, WindowListed(window.windowID),
           ShareableWindow(window.windowID),
           capture.stopError ? capture.stopError.description.UTF8String : "none");
  }
  [capture stop];
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "child") return RunChild();
  const std::string self_path = argv[0];
  return spike::RunApp(
      [] {
        NSView* view = [[NSView alloc] init];
        view.wantsLayer = YES;
        view.layer.backgroundColor = CGColorCreateSRGB(0.2, 0.6, 0.3, 1);
        g_window = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(300, 300, 640, 360)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        g_window.releasedWhenClosed = NO;
        g_window.title = @"window events spike";
        g_window.contentView = view;
        [g_window makeKeyAndOrderFront:nil];
      },
      [self_path]() -> int {
        usleep(800000);
        const CGWindowID id = static_cast<CGWindowID>(g_window.windowNumber);
        NSError* error = nil;
        SCShareableContent* content = spike::GetShareableContent(&error);
        SCWindow* window = content ? spike::FindWindow(content, id) : nil;
        if (!window) {
          printf("window not found\n");
          return 2;
        }
        printf("SCWindow %u: frame %s, layer %ld, onScreen %d, active %d, title '%s', app %s\n",
               window.windowID, NSStringFromRect(NSRectFromCGRect(window.frame)).UTF8String,
               static_cast<long>(window.windowLayer), window.onScreen, window.active,
               window.title.UTF8String, window.owningApplication.bundleIdentifier.UTF8String);
        SCContentFilter* filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
        SCShareableContentInfo* info = [SCShareableContent infoForFilter:filter];
        printf("filter info: content %s, scale %.2f\n",
               NSStringFromRect(NSRectFromCGRect(info.contentRect)).UTF8String,
               info.pointPixelScale);
        SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
        config.width = 1280;
        config.height = 720;
        config.minimumFrameInterval = CMTimeMake(1, 30);
        config.scalesToFit = YES;
        config.preservesAspectRatio = YES;
        config.ignoreShadowsSingleWindow = YES;
        EventCapture* capture = [[EventCapture alloc] init];
        if (NSError* e = [capture startWithFilter:filter configuration:config]) {
          printf("start failed: %s\n", e.localizedDescription.UTF8String);
          return 2;
        }
        const std::vector<std::pair<const char*, std::function<void()>>> steps = {
            {"resize to 900x500", [] { OnMain(^{ [g_window setFrame:NSMakeRect(300, 300, 900, 500) display:YES]; }); }},
            {"minimize", [] { OnMain(^{ [g_window miniaturize:nil]; }); }},
            {"restore", [] { OnMain(^{ [g_window deminiaturize:nil]; }); }},
            {"hide (orderOut)", [] { OnMain(^{ [g_window orderOut:nil]; }); }},
            {"show again", [] { OnMain(^{ [g_window makeKeyAndOrderFront:nil]; }); }},
            {"close and release", [] { OnMain(^{ [g_window close]; g_window = nil; }); }},
        };
        for (const auto& [name, action] : steps) {
          sleep(2);
          printf("%.2f %s (window listed: %d)\n", spike::HostNow(), name, WindowListed(id));
          action();
        }
        for (int i = 0; i < 6; ++i) {
          usleep(500000);
          printf("%.2f after close: window listed %d, stream error %s\n", spike::HostNow(),
                 WindowListed(id),
                 capture.stopError ? capture.stopError.description.UTF8String : "none");
        }
        [capture stop];
        [capture printReport];
        WatchChildWindow(self_path.c_str());
        return 0;
      });
}
