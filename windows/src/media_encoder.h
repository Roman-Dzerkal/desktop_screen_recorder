#ifndef DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_

#include "audio_sink.h"
#include "video_encoder.h"

namespace desktop_screen_recorder {

// An encoder that writes video and, with VideoEncoderConfig::audio, an
// audio track into one file.
class IMediaEncoder : public IVideoEncoder, public IAudioSink {};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MEDIA_ENCODER_H_
