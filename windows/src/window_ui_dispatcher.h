#ifndef DESKTOP_SCREEN_RECORDER_WINDOW_UI_DISPATCHER_H_
#define DESKTOP_SCREEN_RECORDER_WINDOW_UI_DISPATCHER_H_

#include <windows.h>

#include <flutter/plugin_registrar_windows.h>

#include <deque>
#include <mutex>
#include <optional>

#include "ui_dispatcher.h"

namespace desktop_screen_recorder {

// Dispatches tasks to the UI thread by posting a private message to the
// Flutter top-level window and running the tasks in its window procedure.
class WindowUiDispatcher final : public IUiDispatcher {
 public:
  explicit WindowUiDispatcher(flutter::PluginRegistrarWindows* registrar);
  ~WindowUiDispatcher() override;

  WindowUiDispatcher(const WindowUiDispatcher&) = delete;
  WindowUiDispatcher& operator=(const WindowUiDispatcher&) = delete;

  void Post(std::function<void()> task) override;

 private:
  std::optional<LRESULT> HandleWindowMessage(HWND hwnd, UINT message,
                                             WPARAM wparam, LPARAM lparam);

  flutter::PluginRegistrarWindows* registrar_;
  int delegate_id_ = 0;
  HWND view_window_ = nullptr;  // Child window of the Flutter view.
  UINT message_ = 0;

  std::mutex mutex_;
  std::deque<std::function<void()>> tasks_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WINDOW_UI_DISPATCHER_H_
