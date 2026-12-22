#ifndef DESKTOP_SCREEN_RECORDER_MAIN_CONTEXT_DISPATCHER_H_
#define DESKTOP_SCREEN_RECORDER_MAIN_CONTEXT_DISPATCHER_H_

#include <glib.h>

#include <functional>
#include <memory>

#include "ui_dispatcher.h"

namespace desktop_screen_recorder {

// Runs tasks on the thread that iterates a GLib main context, in the order
// they were posted. The default context is the GTK main thread, which is the
// Flutter platform thread.
class MainContextDispatcher final : public IUiDispatcher {
 public:
  explicit MainContextDispatcher(GMainContext* context = nullptr);

  // Must be destroyed on the context's thread; queued tasks are dropped.
  ~MainContextDispatcher() override;

  MainContextDispatcher(const MainContextDispatcher&) = delete;
  MainContextDispatcher& operator=(const MainContextDispatcher&) = delete;

  void Post(std::function<void()> task) override;

 private:
  GMainContext* context_;
  // Read and written on the context's thread only.
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MAIN_CONTEXT_DISPATCHER_H_
