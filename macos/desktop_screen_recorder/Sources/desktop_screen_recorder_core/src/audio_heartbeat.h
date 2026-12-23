#ifndef DESKTOP_SCREEN_RECORDER_AUDIO_HEARTBEAT_H_
#define DESKTOP_SCREEN_RECORDER_AUDIO_HEARTBEAT_H_

#include <dispatch/dispatch.h>

#include <functional>

namespace desktop_screen_recorder {

// Calls |beat| every 100 ms on |queue| (the queue that delivers the source's
// packets, so the two never overlap) until Stop(). A source sends a
// heartbeat packet from it: while nothing comes (a device that was
// unplugged, a stream that stalls) the timeline still moves on with silence.
class AudioHeartbeat {
 public:
  AudioHeartbeat(dispatch_queue_t queue, std::function<void()> beat);
  ~AudioHeartbeat();  // Stops.

  AudioHeartbeat(const AudioHeartbeat&) = delete;
  AudioHeartbeat& operator=(const AudioHeartbeat&) = delete;

  // After it returns |beat| is not called any more. Not from |queue|.
  void Stop();

 private:
  dispatch_queue_t queue_;
  dispatch_source_t timer_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AUDIO_HEARTBEAT_H_
