#ifndef DESKTOP_SCREEN_RECORDER_MAC_RECORDING_SESSION_H_
#define DESKTOP_SCREEN_RECORDER_MAC_RECORDING_SESSION_H_

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

#include "capture_source.h"
#include "geometry.h"
#include "latest_frame_slot.h"
#include "recording_session_interface.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// One recording: connects a capture source, whose frames already have the
// video size, to a video encoder.
//
// Frames are written at a constant rate of |fps|. When the screen does not
// change, the last frame is repeated; when the encoder falls behind, frames
// are skipped. Either way the video timeline matches wall-clock time. The
// same rules as the Windows and Linux sessions: a change to one usually
// belongs in the others.
class MacRecordingSession final : public IRecordingSession {
 public:
  // |size| is the size of the capture's frames: even.
  MacRecordingSession(std::unique_ptr<ICaptureSource> capture,
                      std::unique_ptr<IVideoEncoder> encoder, VideoSize size);

  // Stops without finalizing if still running.
  ~MacRecordingSession() override;

  MacRecordingSession(const MacRecordingSession&) = delete;
  MacRecordingSession& operator=(const MacRecordingSession&) = delete;

  // Returns once the first frame has been captured.
  void Start(const RecordingOptions& options, ErrorHandler on_error,
             ClosedHandler on_source_closed) override;
  void Pause() override;
  void Resume() override;
  RecordingSummary Stop() override;

 private:
  void Run();
  void Halt();
  void Fail(const RecorderError& error);
  void OnSourceClosed();
  int64_t TimestampHns(int64_t frame_index) const;

  // The slot is first: it outlives the capture that fills it.
  LatestFrameSlot slot_;
  std::unique_ptr<IVideoEncoder> encoder_;
  std::unique_ptr<ICaptureSource> capture_;
  const VideoSize size_;

  uint32_t fps_ = 0;
  ErrorHandler on_error_;
  ClosedHandler on_source_closed_;
  std::thread worker_;

  std::mutex mutex_;  // Guards everything below.
  std::condition_variable wake_;
  bool stop_requested_ = false;
  bool paused_ = false;
  int64_t paused_at_hns_ = 0;
  int64_t start_hns_ = 0;  // Time of video frame 0, moved forward by every pause.
  std::optional<RecorderError> error_;
  bool source_closed_ = false;
  int64_t frames_in_timeline_ = 0;  // Index of the last written frame + 1.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MAC_RECORDING_SESSION_H_
