// Experiment: the Screen Recording permission of an app bundle, and the
// system picker. Built as tcc_spike.app; start it with `open` so that it is
// its own responsible process (started from a terminal, the terminal's
// permission would count):
//
//   open -W -n --stdout /tmp/tcc.txt build/macos-spikes/tcc_spike.app --args <mode>
//
// Modes:
//   status   Preflight, and whether SCShareableContent works.
//   request  CGRequestScreenCaptureAccess, then for 60 s every 2 s: does
//            access arrive without relaunching the app?
//   picker   Shows SCContentSharingPicker and records one frame of the
//            choice. Does it work without the Screen Recording permission?
#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <string>

#include "spike_capture.h"
#include "spike_utils.h"

@interface PickerObserver : NSObject <SCContentSharingPickerObserver>
@property(atomic, strong) SCContentFilter* filter;
@property(atomic) BOOL cancelled;
@property(atomic, strong) NSError* error;
@end

@implementation PickerObserver
- (void)contentSharingPicker:(SCContentSharingPicker*)picker
          didUpdateWithFilter:(SCContentFilter*)filter
                    forStream:(SCStream*)stream {
  self.filter = filter;
}
- (void)contentSharingPicker:(SCContentSharingPicker*)picker didCancelForStream:(SCStream*)stream {
  self.cancelled = YES;
}
- (void)contentSharingPickerStartDidFailWithError:(NSError*)error {
  self.error = error;
}
@end

namespace {

bool ContentWorks(std::string* detail) {
  NSError* error = nil;
  SCShareableContent* content = spike::GetShareableContent(&error);
  if (!content) {
    *detail = error.localizedDescription.UTF8String;
    return false;
  }
  *detail = std::to_string(content.displays.count) + " displays, " +
            std::to_string(content.windows.count) + " windows";
  return true;
}

void PrintStatus(const char* when) {
  std::string detail;
  const bool works = ContentWorks(&detail);
  printf("%s: preflight %d, SCShareableContent %s (%s)\n", when, CGPreflightScreenCaptureAccess(),
         works ? "works" : "fails", detail.c_str());
  fflush(stdout);
}

int RunPicker() {
  PickerObserver* observer = [[PickerObserver alloc] init];
  dispatch_sync(dispatch_get_main_queue(), ^{
    SCContentSharingPicker* picker = SCContentSharingPicker.sharedPicker;
    SCContentSharingPickerConfiguration* config = [[SCContentSharingPickerConfiguration alloc] init];
    config.allowedPickerModes =
        SCContentSharingPickerModeSingleDisplay | SCContentSharingPickerModeSingleWindow;
    picker.defaultConfiguration = config;
    [picker addObserver:observer];
    picker.active = YES;
    [picker present];
  });
  printf("picker shown; choose a display or a window (or cancel)\n");
  fflush(stdout);
  const double deadline = spike::HostNow() + 120;
  while (!observer.filter && !observer.cancelled && !observer.error &&
         spike::HostNow() < deadline) {
    usleep(100000);
  }
  if (!observer.filter) {
    printf("no choice: cancelled %d, error %s\n", observer.cancelled,
           observer.error ? observer.error.localizedDescription.UTF8String : "none");
    return 1;
  }
  SCShareableContentInfo* info = [SCShareableContent infoForFilter:observer.filter];
  printf("chosen: style %ld, content %s, scale %.2f\n", static_cast<long>(info.style),
         NSStringFromRect(NSRectFromCGRect(info.contentRect)).UTF8String, info.pointPixelScale);
  SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
  config.width = 640;
  config.height = 360;
  SpikeCapture* capture = [[SpikeCapture alloc] init];
  if (NSError* e = [capture startWithFilter:observer.filter configuration:config]) {
    printf("stream of the choice failed: %s (code %ld)\n", e.localizedDescription.UTF8String,
           static_cast<long>(e.code));
    return 1;
  }
  const bool frame = [capture waitForFrame:3];
  [capture stop];
  printf("frame of the choice: %s; preflight %d\n", frame ? "yes" : "no",
         CGPreflightScreenCaptureAccess());
  dispatch_sync(dispatch_get_main_queue(), ^{
    SCContentSharingPicker.sharedPicker.active = NO;
  });
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "status";
  return spike::RunApp([] {},
                       [mode]() -> int {
                         PrintStatus("start");
                         if (mode == "request") {
                           printf("CGRequestScreenCaptureAccess: %d\n",
                                  CGRequestScreenCaptureAccess());
                           for (int i = 0; i < 30; ++i) {
                             sleep(2);
                             PrintStatus(("after " + std::to_string(2 * (i + 1)) + " s").c_str());
                             if (CGPreflightScreenCaptureAccess()) break;
                           }
                         } else if (mode == "picker") {
                           return RunPicker();
                         }
                         return 0;
                       });
}
