#ifndef DESKTOP_SCREEN_RECORDER_PCM_SAMPLE_READER_H_
#define DESKTOP_SCREEN_RECORDER_PCM_SAMPLE_READER_H_

#import <CoreMedia/CoreMedia.h>

#include <cstdint>
#include <vector>

namespace desktop_screen_recorder {

// Reads a buffer of 32-bit float PCM, interleaved or planar, mono or with
// more channels, into |out| as interleaved stereo (mono is copied to both
// channels, channels after the second are dropped). Returns the number of
// frames; 0 for an empty buffer or another sample format.
uint32_t ReadStereoFloat(CMSampleBufferRef sample, std::vector<float>& out);

// The buffer's presentation time on the monotonic clock of
// MonotonicNowHns() (ScreenCaptureKit and AVCaptureSession stamp with the
// host clock, which is the same), in 100 ns units.
int64_t PresentationTimeHns(CMSampleBufferRef sample);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PCM_SAMPLE_READER_H_
