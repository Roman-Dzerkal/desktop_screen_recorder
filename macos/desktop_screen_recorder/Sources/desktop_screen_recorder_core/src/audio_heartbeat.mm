#include "audio_heartbeat.h"

#include <memory>
#include <utility>

namespace desktop_screen_recorder {

AudioHeartbeat::AudioHeartbeat(dispatch_queue_t queue, std::function<void()> beat)
    : queue_(queue), timer_(dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue)) {
  auto handler = std::make_shared<std::function<void()>>(std::move(beat));
  dispatch_source_set_event_handler(timer_, ^{
    (*handler)();
  });
  dispatch_source_set_timer(timer_, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC),
                            100 * NSEC_PER_MSEC, 10 * NSEC_PER_MSEC);
  dispatch_resume(timer_);
}

AudioHeartbeat::~AudioHeartbeat() { Stop(); }

void AudioHeartbeat::Stop() {
  if (!timer_) return;
  dispatch_source_cancel(timer_);
  dispatch_sync(queue_, ^{
                });  // A handler that already started has returned.
  timer_ = nullptr;
}

}  // namespace desktop_screen_recorder
