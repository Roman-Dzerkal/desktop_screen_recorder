#ifndef DESKTOP_SCREEN_RECORDER_UI_DISPATCHER_H_
#define DESKTOP_SCREEN_RECORDER_UI_DISPATCHER_H_

#include <functional>

namespace desktop_screen_recorder {

// Runs tasks on the Flutter platform (UI) thread. Flutter channel replies
// and events must be sent from that thread.
class IUiDispatcher {
 public:
  virtual ~IUiDispatcher() = default;

  // Thread-safe. Tasks still queued when the dispatcher is destroyed are
  // dropped.
  virtual void Post(std::function<void()> task) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_UI_DISPATCHER_H_
