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

#include "audio_file_writer.h"
#include "audio_recorder.h"
#include "audio_sink.h"
#include "audio_sink_fanout.h"
#include "capture_source.h"
#include "frame_processor.h"
#include "latest_frame_slot.h"
#include "recorder_error.h"
#include "recording_session_interface.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// One recording: connects a capture source to a video encoder through a
// frame processor (crop and scale).
//
// Frames are written at a constant rate of |fps|. When the screen does not
// change, the last frame is repeated; when the encoder falls behind, frames
// are skipped. Either way the video timeline matches wall-clock time.
// An optional audio track shares the start time and is padded to the
// length of the video when the recording stops.
class RecordingSession final : public IRecordingSession {
 public:
  // |processor| turns captured frames into video frames; null passes them
  // through at the capture size. With |audio|, the track is written to
  // |audio_sink|, usually the encoder itself, which must then also accept
  // VideoEncoderConfig::audio. With |audio_file| the same track is also
  // written to that file, opened and finalized with the video.
  RecordingSession(std::unique_ptr<ICaptureSource> capture,
                   std::unique_ptr<IVideoEncoder> encoder,
                   winrt::com_ptr<ID3D11Device> device,
                   std::unique_ptr<IFrameProcessor> processor = nullptr,
                   std::unique_ptr<AudioRecorder> audio = nullptr,
                   IAudioSink* audio_sink = nullptr,
                   std::unique_ptr<IAudioFileWriter> audio_file = nullptr);

  // Stops without finalizing if still running.
  ~RecordingSession() override;

  RecordingSession(const RecordingSession&) = delete;
  RecordingSession& operator=(const RecordingSession&) = delete;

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

  std::unique_ptr<ICaptureSource> capture_;
  std::unique_ptr<IVideoEncoder> encoder_;
  std::unique_ptr<IAudioFileWriter> audio_file_;
  IAudioSink* audio_sink_ = nullptr;
  std::optional<AudioSinkFanout> fanout_;  // To |audio_sink_| and |audio_file_|.
  // After the sinks: destroyed first, so it stops writing to them.
  std::unique_ptr<AudioRecorder> audio_;
  std::unique_ptr<IFrameProcessor> processor_;
  winrt::com_ptr<ID3D11Device> device_;
  std::unique_ptr<LatestFrameSlot> slot_;

  uint32_t fps_ = 0;
  VideoSize video_size_{};
  ErrorHandler on_error_;
  ClosedHandler on_source_closed_;
  std::thread worker_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_requested_ = false;
  bool paused_ = false;
  int64_t paused_at_hns_ = 0;  // QPC time of the current pause.
  // Wall-clock time of video frame 0, moved forward by every pause.
  std::chrono::steady_clock::time_point start_;
  std::optional<RecorderError> error_;
  bool source_closed_ = false;
  int64_t frames_in_timeline_ = 0;  // Index of the last written frame + 1.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_RECORDING_SESSION_H_
