// Reads the audio track of a file back and measures tones in it.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_AUDIO_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_AUDIO_TEST_UTILS_H_

#import <AVFoundation/AVFoundation.h>

#include <cmath>
#include <string>
#include <vector>

#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

struct AudioFileInfo {
  bool readable = false;
  std::string codec;  // "aac " or "lpcm".
  double sample_rate = 0;
  int channels = 0;
  int bits = 0;              // Of PCM; 0 for AAC.
  double track_duration = 0;  // Seconds.
  std::vector<float> samples;  // Decoded, 48 kHz stereo interleaved.
  double Seconds() const { return samples.size() / 2.0 / 48000.0; }
};

inline AudioFileInfo ReadAudioFile(const std::string& path) {
  AudioFileInfo info;
  @autoreleasepool {
    AVURLAsset* asset =
        [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(path.c_str())] options:nil];
    AVAssetTrack* track = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
    if (!track) return info;
    CMAudioFormatDescriptionRef format =
        (__bridge CMAudioFormatDescriptionRef)track.formatDescriptions.firstObject;
    const AudioStreamBasicDescription* asbd =
        CMAudioFormatDescriptionGetStreamBasicDescription(format);
    info.codec = FourCc(asbd->mFormatID);
    info.sample_rate = asbd->mSampleRate;
    info.channels = static_cast<int>(asbd->mChannelsPerFrame);
    info.bits = static_cast<int>(asbd->mBitsPerChannel);
    info.track_duration = CMTimeGetSeconds(track.timeRange.duration);

    NSError* error = nil;
    AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
    AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput
        assetReaderTrackOutputWithTrack:track
                         outputSettings:@{
                           AVFormatIDKey : @(kAudioFormatLinearPCM),
                           AVSampleRateKey : @48000,
                           AVNumberOfChannelsKey : @2,
                           AVLinearPCMBitDepthKey : @32,
                           AVLinearPCMIsFloatKey : @YES,
                           AVLinearPCMIsNonInterleaved : @NO,
                           AVLinearPCMIsBigEndianKey : @NO,
                         }];
    [reader addOutput:output];
    if (![reader startReading]) return info;
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer]) {
      CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
      const size_t length = CMBlockBufferGetDataLength(block);
      const size_t start = info.samples.size();
      info.samples.resize(start + length / sizeof(float));
      CMBlockBufferCopyDataBytes(block, 0, length, info.samples.data() + start);
      CFRelease(sample);
    }
    info.readable = reader.status == AVAssetReaderStatusCompleted;
  }
  return info;
}

// Interleaved stereo: a sine of |frequency| in both channels.
inline std::vector<float> Tone(double frequency, uint32_t frames, float amplitude = 0.5f,
                               uint32_t first_frame = 0) {
  std::vector<float> samples(frames * 2);
  for (uint32_t i = 0; i < frames; ++i) {
    const float v = amplitude * static_cast<float>(std::sin(2 * M_PI * frequency *
                                                            (first_frame + i) / 48000.0));
    samples[2 * i] = samples[2 * i + 1] = v;
  }
  return samples;
}

// The amplitude of |frequency| (Goertzel) in the left channel of the frames
// [first, first + count) of interleaved stereo |samples|.
inline double ToneAmplitude(const std::vector<float>& samples, double frequency, size_t first,
                            size_t count) {
  const size_t frames = samples.size() / 2;
  if (first >= frames) return 0;
  if (first + count > frames) count = frames - first;
  if (count == 0) return 0;
  const double w = 2 * M_PI * frequency / 48000.0;
  const double coefficient = 2 * std::cos(w);
  double s1 = 0, s2 = 0;
  for (size_t i = first; i < first + count; ++i) {
    const double s = samples[2 * i] + coefficient * s1 - s2;
    s2 = s1;
    s1 = s;
  }
  const double power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
  return 2 * std::sqrt(std::max(power, 0.0)) / count;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_AUDIO_TEST_UTILS_H_
