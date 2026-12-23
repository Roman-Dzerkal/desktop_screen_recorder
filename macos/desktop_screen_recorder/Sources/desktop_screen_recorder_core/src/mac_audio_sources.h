#ifndef DESKTOP_SCREEN_RECORDER_MAC_AUDIO_SOURCES_H_
#define DESKTOP_SCREEN_RECORDER_MAC_AUDIO_SOURCES_H_

#include <functional>
#include <memory>
#include <vector>

#include "audio_device_provider.h"
#include "audio_source.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// What builds each kind of source; tests put fakes in.
struct AudioSourceMakers {
  std::function<std::unique_ptr<IAudioSource>()> system_audio;
  std::function<std::unique_ptr<IAudioSource>(const std::string& device_id)> microphone;
  std::function<void()> require_microphone_access;
};

// The real ones: SckSystemAudioSource, AvMicrophoneSource and
// RequireMicrophoneAccess.
AudioSourceMakers MacAudioSourceMakers();

// The sources that |options| ask for. Before any is built, an unknown
// microphone fails with kAudioDeviceNotFound (|devices|), a missing
// Microphone permission with kAudioUnavailable.
std::vector<std::unique_ptr<IAudioSource>> CreateMacAudioSources(
    const AudioCaptureOptions& options, const IAudioDeviceProvider& devices,
    const AudioSourceMakers& makers);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MAC_AUDIO_SOURCES_H_
