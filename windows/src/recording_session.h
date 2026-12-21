#ifndef DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_H_
#define DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "capture_source.h"
#include "latest_frame_slot.h"
#include "recorder_error.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

struct RecordingOptions {
  std::wstring output_path;
  uint32_t fps;
};

struct RecordingSummary {
  uint32_t width;
  uint32_t height;
  int64_t duration_hns;  // Length of the video timeline.
};

// One recording: connects a capture source to a video encoder.
//
// Frames are written at a constant rate of |fps|. When the screen does not
// change, the last frame is repeated; when the encoder falls behind, frames
// are skipped. Either way the video timeline matches wall-clock time.
class RecordingSession {
 public:
  using ErrorHandler = std::function<void(const RecorderError&)>;

  RecordingSession(std::unique_ptr<ICaptureSource> capture,
                   std::unique_ptr<IVideoEncoder> encoder,
                   winrt::com_ptr<ID3D11Device> device);

  // Stops without finalizing if still running.
  ~RecordingSession();

  RecordingSession(const RecordingSession&) = delete;
  RecordingSession& operator=(const RecordingSession&) = delete;

  // Opens the output and starts recording. Returns once the first frame has
  // been captured. |on_error| is called at most once, from a background
  // thread, if recording fails later. Throws RecorderErrorException.
  void Start(const RecordingOptions& options, ErrorHandler on_error);

  // Stops recording and finalizes the file. Returns only after the file is
  // complete. Throws RecorderErrorException, including the error that ended
  // the recording early, if any.
  RecordingSummary Stop();

 private:
  void Run();
  void Halt();
  void Fail(const RecorderError& error);
  int64_t TimestampHns(int64_t frame_index) const;

  std::unique_ptr<ICaptureSource> capture_;
  std::unique_ptr<IVideoEncoder> encoder_;
  winrt::com_ptr<ID3D11Device> device_;
  std::unique_ptr<LatestFrameSlot> slot_;

  uint32_t fps_ = 0;
  VideoSize video_size_{};
  ErrorHandler on_error_;
  std::thread worker_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_requested_ = false;
  std::optional<RecorderError> error_;
  int64_t frames_in_timeline_ = 0;  // Index of the last written frame + 1.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_H_
