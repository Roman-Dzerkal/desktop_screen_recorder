#ifndef DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_AUDIO_SOURCE_H_
#define DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_AUDIO_SOURCE_H_

#include <memory>

#include "audio_source.h"

namespace desktop_screen_recorder {

// What the Mac plays, from its own ScreenCaptureKit stream of the main
// display (a window filter would give only that window's app): video of 2x2
// pixels once a second, audio 48 kHz stereo, this app's own sound included,
// as on Windows and Linux. ScreenCaptureKit sends silence while nothing
// plays; heartbeats cover a stream that stalls. Needs the Screen Recording
// permission (kPermissionDenied), also with the system picker.
class SckSystemAudioSource final : public IAudioSource {
 public:
  SckSystemAudioSource();
  ~SckSystemAudioSource() override;

  AudioFormat format() const override { return {48000, 2}; }
  void Start(PacketHandler on_packet, ErrorHandler on_error) override;
  void Stop() override;

 struct State;  // Internal; public for the Objective-C output.

 private:
  std::shared_ptr<State> state_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCK_SYSTEM_AUDIO_SOURCE_H_
