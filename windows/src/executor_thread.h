#ifndef DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
#define DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_

#include <windows.h>
#include <unknwn.h>

#include <winrt/base.h>

namespace desktop_screen_recorder {

// Run by RecorderController on its session thread: sessions use WinRT/COM
// objects from it.
inline void InitializeExecutorThread() {
  winrt::init_apartment(winrt::apartment_type::multi_threaded);
}
inline void UninitializeExecutorThread() { winrt::uninit_apartment(); }

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_EXECUTOR_THREAD_H_
