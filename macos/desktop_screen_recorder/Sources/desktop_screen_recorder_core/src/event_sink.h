#ifndef DESKTOP_SCREEN_RECORDER_EVENT_SINK_H_
#define DESKTOP_SCREEN_RECORDER_EVENT_SINK_H_

#import <Foundation/Foundation.h>

#include "recorder_error.h"

namespace desktop_screen_recorder {

// Receives the events of the state channel. Used on the UI thread only.
class IEventSink {
 public:
  virtual ~IEventSink() = default;

  // A state name or a result map.
  virtual void Send(id event) = 0;
  virtual void SendError(const RecorderError& error) = 0;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_EVENT_SINK_H_
