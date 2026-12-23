#ifndef DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
#define DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_

namespace desktop_screen_recorder {

// Run by RecorderController on its session thread. Nothing to set up on
// macOS: the thread has no autorelease pool of its own, so every task that
// uses Objective-C objects wraps its body in @autoreleasepool.
inline void InitializeExecutorThread() {}
inline void UninitializeExecutorThread() {}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
