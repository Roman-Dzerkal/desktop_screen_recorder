#include "main_queue_dispatcher.h"

#include <utility>

namespace desktop_screen_recorder {

MainQueueDispatcher::MainQueueDispatcher(dispatch_queue_t queue) : queue_(queue) {}

MainQueueDispatcher::~MainQueueDispatcher() { *alive_ = false; }

void MainQueueDispatcher::Post(std::function<void()> task) {
  // The block keeps its own copies of |task| and |alive|.
  dispatch_async(queue_, [alive = alive_, task = std::move(task)] {
    if (*alive) task();
  });
}

}  // namespace desktop_screen_recorder
