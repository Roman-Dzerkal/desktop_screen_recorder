#ifndef DESKTOP_SCREEN_RECORDER_MAIN_QUEUE_DISPATCHER_H_
#define DESKTOP_SCREEN_RECORDER_MAIN_QUEUE_DISPATCHER_H_

#include <dispatch/dispatch.h>

#include <atomic>
#include <functional>
#include <memory>

#include "ui_dispatcher.h"

namespace desktop_screen_recorder {

// Runs tasks on a serial dispatch queue, in the order they were posted. The
// default is the main queue, which is the Flutter platform thread.
class MainQueueDispatcher final : public IUiDispatcher {
 public:
  explicit MainQueueDispatcher(dispatch_queue_t queue = dispatch_get_main_queue());

  // Queued tasks are dropped. May be destroyed on any thread.
  ~MainQueueDispatcher() override;

  MainQueueDispatcher(const MainQueueDispatcher&) = delete;
  MainQueueDispatcher& operator=(const MainQueueDispatcher&) = delete;

  void Post(std::function<void()> task) override;

 private:
  dispatch_queue_t queue_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MAIN_QUEUE_DISPATCHER_H_
