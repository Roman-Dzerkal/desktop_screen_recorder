#include "window_ui_dispatcher.h"

#include <utility>

namespace desktop_screen_recorder {

WindowUiDispatcher::WindowUiDispatcher(flutter::PluginRegistrarWindows* registrar)
    : registrar_(registrar),
      message_(RegisterWindowMessageW(L"DesktopScreenRecorder.Dispatch")) {
  if (flutter::FlutterView* view = registrar_->GetView()) {
    view_window_ = view->GetNativeWindow();
  }
  delegate_id_ = registrar_->RegisterTopLevelWindowProcDelegate(
      [this](HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        return HandleWindowMessage(hwnd, message, wparam, lparam);
      });
}

WindowUiDispatcher::~WindowUiDispatcher() {
  registrar_->UnregisterTopLevelWindowProcDelegate(delegate_id_);
}

void WindowUiDispatcher::Post(std::function<void()> task) {
  {
    std::lock_guard lock(mutex_);
    tasks_.push_back(std::move(task));
  }
  // Resolve the top-level window now, not at registration: the runner
  // registers plugins before it parents the Flutter view into its window.
  if (HWND window = view_window_ ? GetAncestor(view_window_, GA_ROOT) : nullptr) {
    PostMessageW(window, message_, 0, 0);
  }
}

std::optional<LRESULT> WindowUiDispatcher::HandleWindowMessage(HWND, UINT message,
                                                               WPARAM, LPARAM) {
  if (message_ == 0 || message != message_) return std::nullopt;

  std::deque<std::function<void()>> tasks;
  {
    std::lock_guard lock(mutex_);
    tasks.swap(tasks_);
  }
  for (auto& task : tasks) task();
  return 0;
}

}  // namespace desktop_screen_recorder
