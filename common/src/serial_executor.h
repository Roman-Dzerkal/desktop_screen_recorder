#ifndef DESKTOP_SCREEN_RECORDER_SERIAL_EXECUTOR_H_
#define DESKTOP_SCREEN_RECORDER_SERIAL_EXECUTOR_H_

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace desktop_screen_recorder {

// Runs tasks one at a time, in order, on a dedicated background thread.
class SerialExecutor {
 public:
  using Task = std::function<void()>;

  // |on_thread_start| / |on_thread_end| run on the worker thread, e.g. to
  // initialize COM.
  explicit SerialExecutor(Task on_thread_start = nullptr,
                          Task on_thread_end = nullptr);

  // Runs the queued tasks, then joins the thread.
  ~SerialExecutor();

  SerialExecutor(const SerialExecutor&) = delete;
  SerialExecutor& operator=(const SerialExecutor&) = delete;

  // Queues |task|. Ignored after Shutdown().
  void Post(Task task);

  // Runs the queued tasks and joins the thread. Idempotent. Must not be
  // called from a task.
  void Shutdown();

 private:
  void Run();

  Task on_thread_start_;
  Task on_thread_end_;
  std::mutex mutex_;
  std::condition_variable has_work_;
  std::deque<Task> tasks_;
  bool shutting_down_ = false;
  std::thread thread_;  // Last: starts after the other members exist.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SERIAL_EXECUTOR_H_
