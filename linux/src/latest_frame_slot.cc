#include "latest_frame_slot.h"

#include <utility>

namespace desktop_screen_recorder {

void LatestFrameSlot::Put(const CapturedFrame& frame) {
  FrameSnapshot next{GstBufferPtr(gst_buffer_ref(frame.buffer)), frame.info, frame.content, 0};
  std::optional<FrameSnapshot> previous;  // Released after the lock.
  {
    std::lock_guard lock(mutex_);
    next.sequence = latest_ ? latest_->sequence + 1 : 1;
    previous = std::exchange(latest_, std::move(next));
  }
  if (!previous) first_frame_.notify_all();
}

bool LatestFrameSlot::WaitForFirstFrame(std::chrono::milliseconds timeout) {
  std::unique_lock lock(mutex_);
  return first_frame_.wait_for(lock, timeout, [this] { return latest_.has_value(); });
}

std::optional<FrameSnapshot> LatestFrameSlot::Snapshot() const {
  std::lock_guard lock(mutex_);
  if (!latest_) return std::nullopt;
  return FrameSnapshot{GstBufferPtr(gst_buffer_ref(latest_->buffer.get())), latest_->info,
                       latest_->content, latest_->sequence};
}

}  // namespace desktop_screen_recorder
