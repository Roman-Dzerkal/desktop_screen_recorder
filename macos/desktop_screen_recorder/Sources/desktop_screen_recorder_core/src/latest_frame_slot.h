#ifndef DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_
#define DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_

#import <CoreVideo/CoreVideo.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>

#include "capture_source.h"
#include "cf_ptr.h"

namespace desktop_screen_recorder {

// A reference to a captured frame.
struct FrameSnapshot {
  CfPtr<CVPixelBufferRef> pixels;
  uint64_t sequence;  // Differs between frames; the same for a repeated one.
};

// Keeps the most recent captured frame, without copying it.
//
// This is a bounded queue of size one that keeps the newest frame: when the
// consumer is slower than the producer, older frames are dropped.
class LatestFrameSlot {
 public:
  void Put(const CapturedFrame& frame);

  // Waits until the first frame arrives. Returns false on timeout.
  bool WaitForFirstFrame(std::chrono::milliseconds timeout);

  // The latest frame; empty if none has arrived yet.
  std::optional<FrameSnapshot> Snapshot() const;

 private:
  mutable std::mutex mutex_;
  std::condition_variable first_frame_;
  std::optional<FrameSnapshot> latest_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_LATEST_FRAME_SLOT_H_
