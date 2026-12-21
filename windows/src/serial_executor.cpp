#include "serial_executor.h"

#include <utility>

namespace desktop_screen_recorder {

SerialExecutor::SerialExecutor(Task on_thread_start, Task on_thread_end)
    : on_thread_start_(std::move(on_thread_start)),
      on_thread_end_(std::move(on_thread_end)),
      thread_(&SerialExecutor::Run, this) {}

SerialExecutor::~SerialExecutor() { Shutdown(); }

void SerialExecutor::Post(Task task) {
  {
    std::lock_guard lock(mutex_);
    if (shutting_down_) return;
    tasks_.push_back(std::move(task));
  }
  has_work_.notify_one();
}

void SerialExecutor::Shutdown() {
  {
    std::lock_guard lock(mutex_);
    shutting_down_ = true;
  }
  has_work_.notify_one();
  if (thread_.joinable()) thread_.join();
}

void SerialExecutor::Run() {
  if (on_thread_start_) on_thread_start_();
  while (true) {
    Task task;
    {
      std::unique_lock lock(mutex_);
      has_work_.wait(lock, [this] { return shutting_down_ || !tasks_.empty(); });
      if (tasks_.empty()) break;  // Shutting down and drained.
      task = std::move(tasks_.front());
      tasks_.pop_front();
    }
    task();
  }
  if (on_thread_end_) on_thread_end_();
}

}  // namespace desktop_screen_recorder
