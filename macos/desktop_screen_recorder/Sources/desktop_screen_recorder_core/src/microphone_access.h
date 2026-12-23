#ifndef DESKTOP_SCREEN_RECORDER_MICROPHONE_ACCESS_H_
#define DESKTOP_SCREEN_RECORDER_MICROPHONE_ACCESS_H_

namespace desktop_screen_recorder {

// Makes sure the app may record the microphone: shows the system dialog if
// the app never asked (and waits up to 60 s for the answer). Throws
// RecorderErrorException(kAudioUnavailable) when the permission is off or
// the dialog was not answered. Not on the main thread.
void RequireMicrophoneAccess();

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MICROPHONE_ACCESS_H_
