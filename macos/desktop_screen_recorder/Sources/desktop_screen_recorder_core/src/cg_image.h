#ifndef DESKTOP_SCREEN_RECORDER_CG_IMAGE_H_
#define DESKTOP_SCREEN_RECORDER_CG_IMAGE_H_

#import <CoreGraphics/CoreGraphics.h>

#include "bgra_image.h"
#include "cf_ptr.h"

namespace desktop_screen_recorder {

// An opaque sRGB CGImage of |image| (copies the pixels). Throws
// RecorderErrorException(kEncoderUnavailable).
CfPtr<CGImageRef> MakeCgImage(const BgraImage& image);

// |image| drawn into opaque sRGB BGRA pixels of |width| x |height| (scaled
// if its size differs). Throws RecorderErrorException(kCaptureUnavailable).
BgraImage ToBgraImage(CGImageRef image, uint32_t width, uint32_t height);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CG_IMAGE_H_
