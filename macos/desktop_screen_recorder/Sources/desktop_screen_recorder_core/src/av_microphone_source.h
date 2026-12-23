#ifndef DESKTOP_SCREEN_RECORDER_AV_MICROPHONE_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_AV_MICROPHONE_SOURCE_H_

#include <memory>
#include <string>

#include "audio_source.h"

namespace desktop_screen_recorder {

// A microphone through AVCaptureSession, 48 kHz stereo float. |device_id| is
// an AVCaptureDevice.uniqueID; empty: the default microphone at the start.
// A microphone chosen by id is never replaced by another one: while it is
// unplugged the recording gets silence (heartbeats), and it is used again
// when it comes back. The default one is replaced by the new default.
// Needs the Microphone permission (see microphone_access.h).
class AvMicrophoneSource final : public IAudioSource {
 public:
  explicit AvMicrophoneSource(std::string device_id);
  ~AvMicrophoneSource() override;

  AudioFormat format() const override { return {48000, 2}; }
  void Start(PacketHandler on_packet, ErrorHandler on_error) override;
  void Stop() override;

  struct State;  // Internal; public for the Objective-C delegate.

 private:
  std::string device_id_;
  std::shared_ptr<State> state_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_AV_MICROPHONE_SOURCE_H_
