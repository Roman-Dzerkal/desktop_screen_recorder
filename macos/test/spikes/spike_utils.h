// Helpers shared by the macOS spikes: process measurements, clocks, a test
// app with windows, and synchronous access to ScreenCaptureKit.
#ifndef DESKTOP_SCREEN_RECORDER_SPIKE_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_SPIKE_UTILS_H_

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <mach/mach.h>
#include <mach/mach_time.h>
#include <libproc.h>
#include <sys/resource.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
#include <functional>
#include <string>
#include <thread>

namespace spike {

// CPU time of the whole process (all threads), in seconds.
inline double CpuSeconds() {
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  return usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
         (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

// What Activity Monitor calls "Memory": the private memory of the process.
inline double PhysFootprintMb() {
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info),
                &count) != KERN_SUCCESS) {
    return -1;
  }
  return info.phys_footprint / 1048576.0;
}

inline double HostSeconds(uint64_t host_time) {
  static const mach_timebase_info_data_t timebase = [] {
    mach_timebase_info_data_t t;
    mach_timebase_info(&t);
    return t;
  }();
  return static_cast<double>(host_time) * timebase.numer / timebase.denom / 1e9;
}

// mach_absolute_time: the clock of CMClockGetHostTimeClock().
inline double HostNow() { return HostSeconds(mach_absolute_time()); }

// CPU time of all processes named |name| (e.g. VTEncoderXPCService, where
// VideoToolbox encoders run), in seconds. Needs no privileges for processes
// of the same user; others are left out.
inline double ProcessCpuSeconds(const char* name) {
  std::vector<pid_t> pids(4096);
  const int count = proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
  double total = 0;
  for (int i = 0; i < count; ++i) {
    char process_name[2 * MAXCOMLEN + 1] = {};
    proc_name(pids[i], process_name, sizeof(process_name));
    if (strcmp(process_name, name) != 0) continue;
    rusage_info_v2 usage{};
    if (proc_pid_rusage(pids[i], RUSAGE_INFO_V2, reinterpret_cast<rusage_info_t*>(&usage)) == 0) {
      // In mach_absolute_time units, not nanoseconds, on Apple Silicon.
      total += HostSeconds(usage.ri_user_time + usage.ri_system_time);
    }
  }
  return total;
}

inline double SteadyNow() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

inline SCShareableContent* GetShareableContent(NSError** error) {
  __block SCShareableContent* result = nil;
  __block NSError* failure = nil;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [SCShareableContent
      getShareableContentExcludingDesktopWindows:YES
                             onScreenWindowsOnly:YES
                               completionHandler:^(SCShareableContent* content, NSError* e) {
                                 result = content;
                                 failure = e;
                                 dispatch_semaphore_signal(done);
                               }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  if (error) *error = failure;
  return result;
}

inline SCDisplay* MainDisplay(SCShareableContent* content) {
  for (SCDisplay* display in content.displays) {
    if (display.displayID == CGMainDisplayID()) return display;
  }
  return content.displays.firstObject;
}

inline SCWindow* FindWindow(SCShareableContent* content, CGWindowID id) {
  for (SCWindow* window in content.windows) {
    if (window.windowID == id) return window;
  }
  return nil;
}

// Shows a borderless window above the others. Call on the main thread.
inline NSWindow* ShowWindow(NSRect frame, NSView* view) {
  NSWindow* window = [[NSWindow alloc] initWithContentRect:frame
                                                 styleMask:NSWindowStyleMaskBorderless
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
  window.releasedWhenClosed = NO;
  window.level = NSFloatingWindowLevel;
  window.contentView = view;
  [window makeKeyAndOrderFront:nil];
  return window;
}

// Runs |setup| on the main thread, then |work| on a background thread while
// the main thread runs the app (windows need it). Exits with |work|'s result.
inline int RunApp(std::function<void()> setup, std::function<int()> work) {
  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    setup();
    [NSApp activateIgnoringOtherApps:YES];
    std::thread([work] {
      int code;
      @autoreleasepool {
        code = work();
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

}  // namespace spike

#endif  // DESKTOP_SCREEN_RECORDER_SPIKE_UTILS_H_
