#ifndef DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_

#include "audio_sink.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// Writes a video file with an optional audio track. WriteAudio() needs
// VideoEncoderConfig::audio; it may be called from another thread than
// WriteFrame() and does not wait for the video.
class IMediaEncoder : public IVideoEncoder, public IAudioSink {};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_
