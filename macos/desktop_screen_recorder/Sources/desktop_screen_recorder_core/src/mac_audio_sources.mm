#include "mac_audio_sources.h"

#include "av_microphone_source.h"
#include "microphone_access.h"
#include "sck_system_audio_source.h"

namespace desktop_screen_recorder {

AudioSourceMakers MacAudioSourceMakers() {
  return {
      [] { return std::make_unique<SckSystemAudioSource>(); },
      [](const std::string& id) { return std::make_unique<AvMicrophoneSource>(id); },
      [] { RequireMicrophoneAccess(); },
  };
}

std::vector<std::unique_ptr<IAudioSource>> CreateMacAudioSources(
    const AudioCaptureOptions& options, const IAudioDeviceProvider& devices,
    const AudioSourceMakers& makers) {
  if (!options.system_audio && !options.microphone) {
    throw RecorderErrorException(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  if (options.microphone) {
    const std::string& id = options.microphone->device_id;
    bool found = false;
    for (const AudioDeviceInfo& device : devices.List()) {
      if (id.empty() || device.id == id) found = true;
    }
    if (!found) {
      throw RecorderErrorException(
          ErrorCode::kAudioDeviceNotFound,
          id.empty() ? "There is no microphone to record." : "The microphone was not found.");
    }
    makers.require_microphone_access();
  }
  std::vector<std::unique_ptr<IAudioSource>> sources;
  if (options.system_audio) sources.push_back(makers.system_audio());
  if (options.microphone) sources.push_back(makers.microphone(options.microphone->device_id));
  return sources;
}

}  // namespace desktop_screen_recorder
