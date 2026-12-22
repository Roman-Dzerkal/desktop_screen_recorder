#ifndef DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
#define DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_


namespace desktop_screen_recorder {

// Run by RecorderController on its session thread. Nothing to set up on Linux.
inline void InitializeExecutorThread() {}
inline void UninitializeExecutorThread() {}

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
