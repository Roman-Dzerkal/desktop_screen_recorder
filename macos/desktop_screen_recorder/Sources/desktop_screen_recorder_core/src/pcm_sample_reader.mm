#include "pcm_sample_reader.h"

#include <cmath>
#include <cstdlib>

#include "media_time.h"

namespace desktop_screen_recorder {

uint32_t ReadStereoFloat(CMSampleBufferRef sample, std::vector<float>& out) {
  CMAudioFormatDescriptionRef format = CMSampleBufferGetFormatDescription(sample);
  const AudioStreamBasicDescription* asbd =
      format ? CMAudioFormatDescriptionGetStreamBasicDescription(format) : nullptr;
  if (!asbd || asbd->mFormatID != kAudioFormatLinearPCM ||
      !(asbd->mFormatFlags & kAudioFormatFlagIsFloat) || asbd->mBitsPerChannel != 32 ||
      asbd->mChannelsPerFrame == 0) {
    return 0;
  }
  const uint32_t frames = static_cast<uint32_t>(CMSampleBufferGetNumSamples(sample));
  if (frames == 0) return 0;
  const uint32_t channels = asbd->mChannelsPerFrame;
  const bool planar = asbd->mFormatFlags & kAudioFormatFlagIsNonInterleaved;

  // Enough room for one AudioBuffer per channel.
  size_t list_size = 0;
  CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(sample, &list_size, nullptr, 0, nullptr,
                                                          nullptr, 0, nullptr);
  AudioBufferList* list = static_cast<AudioBufferList*>(std::malloc(list_size));
  CMBlockBufferRef block = nullptr;
  const OSStatus status = CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
      sample, nullptr, list, list_size, nullptr, nullptr,
      kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment, &block);
  uint32_t read = 0;
  if (status == noErr) {
    out.resize(size_t{frames} * 2);
    auto value = [&](uint32_t frame, uint32_t channel) -> float {
      if (channel >= channels) channel = channels - 1;  // Mono: both the same.
      if (planar) {
        if (channel >= list->mNumberBuffers) return 0;
        return static_cast<const float*>(list->mBuffers[channel].mData)[frame];
      }
      return static_cast<const float*>(list->mBuffers[0].mData)[size_t{frame} * channels + channel];
    };
    for (uint32_t frame = 0; frame < frames; ++frame) {
      out[2 * frame] = value(frame, 0);
      out[2 * frame + 1] = value(frame, 1);
    }
    read = frames;
  }
  if (block) CFRelease(block);
  std::free(list);
  return read;
}

int64_t PresentationTimeHns(CMSampleBufferRef sample) {
  const CMTime time = CMSampleBufferGetPresentationTimeStamp(sample);
  return std::llround(CMTimeGetSeconds(time) * kHnsPerSecond);
}

}  // namespace desktop_screen_recorder
