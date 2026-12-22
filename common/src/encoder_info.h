#ifndef DESKTOP_SCREEN_RECORDER_ENCODER_INFO_H_
#define DESKTOP_SCREEN_RECORDER_ENCODER_INFO_H_

#include "platform_types.h"

namespace desktop_screen_recorder {

// The H.264 encoder a recording really used.
struct EncoderInfo {
  bool hardware = false;
  PlatformString name;  // Friendly name of the encoder; may be empty.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_ENCODER_INFO_H_
