#include "presence_watched_capture.h"

#include <utility>

namespace desktop_screen_recorder {

PresenceWatchedCapture::PresenceWatchedCapture(std::unique_ptr<ICaptureSource> source,
                                               std::function<bool()> is_present,
                                               std::chrono::milliseconds interval, int misses)
    : source_(std::move(source)),
      is_present_(std::move(is_present)),
      interval_(interval),
      misses_(misses) {}

PresenceWatchedCapture::~PresenceWatchedCapture() { Stop(); }

void PresenceWatchedCapture::Start(FrameHandler on_frame, ErrorHandler on_error,
                                   ClosedHandler on_closed) {
  on_closed_ = std::move(on_closed);
  {
    std::lock_guard lock(mutex_);
    stopping_ = false;
    ended_ = false;
  }
  source_->Start(
      std::move(on_frame),
      [this, on_error = std::move(on_error)](const RecorderError& error) {
        {
          std::lock_guard lock(mutex_);
          if (ended_) return;
          ended_ = true;
        }
        if (on_error) on_error(error);
      },
      [this] { Close(); });
  watcher_ = std::thread(&PresenceWatchedCapture::Watch, this);
}

void PresenceWatchedCapture::Stop() {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
  }
  wake_.notify_all();
  if (watcher_.joinable()) watcher_.join();
  source_->Stop();
}

void PresenceWatchedCapture::Close() {
  {
    std::lock_guard lock(mutex_);
    if (ended_) return;
    ended_ = true;
  }
  if (on_closed_) on_closed_();
}

void PresenceWatchedCapture::Watch() {
  int missing = 0;
  std::unique_lock lock(mutex_);
  while (!stopping_ && !ended_) {
    if (wake_.wait_for(lock, interval_, [this] { return stopping_; })) return;
    lock.unlock();
    missing = is_present_() ? 0 : missing + 1;
    if (missing >= misses_) {
      Close();
      return;
    }
    lock.lock();
  }
}

}  // namespace desktop_screen_recorder
