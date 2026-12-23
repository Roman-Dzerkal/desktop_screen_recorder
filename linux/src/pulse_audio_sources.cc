#include "pulse_audio_sources.h"

#include <string>

#include "pulse_audio_source.h"

namespace desktop_screen_recorder {

namespace {

std::string ResolveMicrophone(const std::string& id, const IAudioDeviceProvider& devices) {
  // The default device comes first. It is named explicitly, because the
  // default source of the server can also be what an output device plays.
  for (const AudioDeviceInfo& device : devices.List()) {
    if (id.empty() || device.id == id) return device.id;
  }
  throw RecorderErrorException(
      ErrorCode::kAudioDeviceNotFound,
      id.empty() ? "There is no microphone to record." : "The microphone was not found.");
}

}  // namespace

std::vector<std::unique_ptr<IAudioSource>> CreatePulseAudioSources(
    const AudioCaptureOptions& options, const IAudioDeviceProvider& devices) {
  std::vector<std::unique_ptr<IAudioSource>> sources;
  if (options.system_audio) {
    sources.push_back(std::make_unique<PulseAudioSource>(PulseAudioSource::kSystemOutput));
  }
  if (options.microphone) {
    const std::string& id = options.microphone->device_id;
    // Never another microphone than the one that was asked for.
    sources.push_back(std::make_unique<PulseAudioSource>(
        ResolveMicrophone(id, devices),
        id.empty() ? WhenUnplugged::kFollowServer : WhenUnplugged::kSilence));
  }
  if (sources.empty()) {
    throw RecorderErrorException(ErrorCode::kAudioUnavailable, "No audio source was selected.");
  }
  return sources;
}

}  // namespace desktop_screen_recorder
