#ifndef DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCES_H_
#define DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCES_H_

#include <memory>
#include <vector>

#include "audio_device_provider.h"
#include "audio_source.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// The sources that |options| ask for. |devices| are the microphones. Throws
// RecorderErrorException(kAudioDeviceNotFound) if the microphone is not among
// them.
std::vector<std::unique_ptr<IAudioSource>> CreatePulseAudioSources(
    const AudioCaptureOptions& options, const IAudioDeviceProvider& devices);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PULSE_AUDIO_SOURCES_H_
