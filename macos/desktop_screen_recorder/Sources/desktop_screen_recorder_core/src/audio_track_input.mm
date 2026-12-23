#include "audio_track_input.h"

#include <unistd.h>

#include <cmath>
#include <string>
#include <utility>

#include "media_time.h"

namespace desktop_screen_recorder {

namespace {

constexpr int kFinishWaitMs = 5000;

NSDictionary* OutputSettings(const AudioStreamConfig& config, AudioTrackFormat format) {
  if (format == AudioTrackFormat::kAac) {
    return @{
      AVFormatIDKey : @(kAudioFormatMPEG4AAC),
      AVSampleRateKey : @(config.sample_rate),
      AVNumberOfChannelsKey : @(config.channels),
      AVEncoderBitRateKey : @(config.bitrate),
    };
  }
  return @{
    AVFormatIDKey : @(kAudioFormatLinearPCM),
    AVSampleRateKey : @(config.sample_rate),
    AVNumberOfChannelsKey : @(config.channels),
    AVLinearPCMBitDepthKey : @16,
    AVLinearPCMIsFloatKey : @NO,
    AVLinearPCMIsBigEndianKey : @NO,
    AVLinearPCMIsNonInterleaved : @NO,
  };
}

// Float interleaved PCM, what AudioRecorder writes.
CMAudioFormatDescriptionRef MakeFloatFormat(const AudioStreamConfig& config) {
  AudioStreamBasicDescription asbd{};
  asbd.mSampleRate = config.sample_rate;
  asbd.mFormatID = kAudioFormatLinearPCM;
  asbd.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
  asbd.mChannelsPerFrame = config.channels;
  asbd.mBitsPerChannel = 32;
  asbd.mBytesPerFrame = 4 * config.channels;
  asbd.mFramesPerPacket = 1;
  asbd.mBytesPerPacket = asbd.mBytesPerFrame;
  CMAudioFormatDescriptionRef format = nullptr;
  CMAudioFormatDescriptionCreate(nullptr, &asbd, 0, nullptr, 0, nullptr, nullptr, &format);
  return format;
}

}  // namespace

AudioTrackInput::AudioTrackInput(const AudioStreamConfig& config, AudioTrackFormat format)
    : config_(config), format_(CfPtr<CMAudioFormatDescriptionRef>::Adopt(MakeFloatFormat(config))) {
  input_ = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeAudio
                                          outputSettings:OutputSettings(config, format)
                                        sourceFormatHint:format_.get()];
  input_.expectsMediaDataInRealTime = YES;
}

void AudioTrackInput::WriterStarted() {
  std::lock_guard lock(mutex_);
  started_ = true;
  FlushLocked();
}

void AudioTrackInput::WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) {
  // Called on the audio sources' dispatch queues: what AVFoundation
  // autoreleases is released with each packet.
  @autoreleasepool {
    WriteAudioInPool(samples, frames, timestamp_hns);
  }
}

void AudioTrackInput::WriteAudioInPool(const float* samples, uint32_t frames,
                                       int64_t timestamp_hns) {
  if (frames == 0) return;
  const size_t bytes = size_t{frames} * config_.channels * sizeof(float);
  CMBlockBufferRef block = nullptr;
  OSStatus status = CMBlockBufferCreateWithMemoryBlock(nullptr, nullptr, bytes, nullptr, nullptr,
                                                       0, bytes, kCMBlockBufferAssureMemoryNowFlag,
                                                       &block);
  if (status == noErr) status = CMBlockBufferReplaceDataBytes(samples, block, 0, bytes);
  CMSampleBufferRef sample = nullptr;
  if (status == noErr) {
    const CMTime time = CMTimeMake(
        std::llround(static_cast<double>(timestamp_hns) * config_.sample_rate / kHnsPerSecond),
        static_cast<int32_t>(config_.sample_rate));
    status = CMAudioSampleBufferCreateReadyWithPacketDescriptions(
        nullptr, block, format_.get(), frames, time, nullptr, &sample);
  }
  if (block) CFRelease(block);
  std::lock_guard lock(mutex_);
  if (status != noErr) {
    if (!error_) error_ = RecorderError{ErrorCode::kRecordingFailed, "Failed to buffer audio.", status};
  }
  if (error_) throw RecorderErrorException(*error_);
  if (finished_) return;
  queue_.push_back(CfPtr<CMSampleBufferRef>::Adopt(sample));
  FlushLocked();
  if (error_) throw RecorderErrorException(*error_);
}

void AudioTrackInput::FlushLocked() {
  if (!started_) return;
  while (!queue_.empty() && !error_ && input_.readyForMoreMediaData) {
    if (![input_ appendSampleBuffer:queue_.front().get()]) {
      error_ = RecorderError{ErrorCode::kRecordingFailed, "Failed to write the audio.",
                             std::nullopt};
      return;
    }
    queue_.pop_front();
  }
}

void AudioTrackInput::Finish() {
  std::unique_lock lock(mutex_);
  if (finished_) return;
  finished_ = true;
  if (started_) {
    for (int waited = 0; !queue_.empty() && !error_ && waited < kFinishWaitMs; ++waited) {
      FlushLocked();
      if (queue_.empty() || error_) break;
      lock.unlock();
      usleep(1000);
      lock.lock();
    }
    [input_ markAsFinished];
  }
  if (error_ || !queue_.empty()) {
    queue_.clear();
    throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                 error_ ? error_->message : "The audio track was not complete.",
                                 error_ ? error_->hresult : std::nullopt);
  }
}

}  // namespace desktop_screen_recorder
