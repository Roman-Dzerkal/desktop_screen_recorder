#include "vt_video_encoder.h"

#include <unistd.h>

#include <chrono>
#include <string>
#include <utility>

#include "media_time.h"
#include "output_file.h"

namespace desktop_screen_recorder {

namespace {

// Frames VideoToolbox may hold. The software encoder keeps 14 before it
// returns the first one, at any frame rate (it does not support
// MaxFrameDelayCount); the hardware one 1 or 2.
constexpr int kMaxInFlight = 24;
// Bits in any second, as a multiple of the average bitrate.
constexpr double kPeakFactor = 1.5;
constexpr auto kWriteTimeout = std::chrono::seconds(5);
NSString* const kSoftwareEncoderId = @"com.apple.videotoolbox.videoencoder.h264";

std::string Describe(NSError* error) {
  return error.localizedDescription.UTF8String ?: "unknown error";
}

CMTime ToCMTime(int64_t hns) { return CMTimeMake(hns, static_cast<int32_t>(kHnsPerSecond)); }

// The display name of an encoder ("Apple H.264 (HW)"), or its id.
std::string EncoderName(NSString* encoder_id) {
  if (!encoder_id) return "";
  CFArrayRef list = nullptr;
  if (VTCopyVideoEncoderList(nullptr, &list) == noErr && list) {
    for (NSDictionary* encoder in (__bridge NSArray*)list) {
      if ([encoder[(id)kVTVideoEncoderList_EncoderID] isEqualToString:encoder_id]) {
        NSString* name = encoder[(id)kVTVideoEncoderList_DisplayName];
        CFRelease(list);
        return name.UTF8String ?: encoder_id.UTF8String;
      }
    }
    CFRelease(list);
  }
  return encoder_id.UTF8String;
}

}  // namespace

VtVideoEncoder::~VtVideoEncoder() {
  Release();
  std::lock_guard lock(mutex_);
  if (writer_ && writer_.status == AVAssetWriterStatusWriting) [writer_ cancelWriting];
}

void VtVideoEncoder::Release() {
  if (!session_) return;
  VTCompressionSessionInvalidate(session_);
  CFRelease(session_);
  session_ = nullptr;
}

void VtVideoEncoder::Open(const VideoEncoderConfig& config) {
  // Tells a missing folder from a read-only one; AVAssetWriter does not.
  CreateOutputFile(config.output_path);
  NSURL* url = [NSURL fileURLWithPath:@(config.output_path.c_str())];
  [[NSFileManager defaultManager] removeItemAtURL:url error:nil];  // AVAssetWriter wants none.
  NSError* error = nil;
  AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL:url
                                                   fileType:AVFileTypeMPEG4
                                                      error:&error];
  if (!writer) {
    throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                 "Failed to create \"" + config.output_path + "\": " +
                                     Describe(error) + ".",
                                 static_cast<PlatformErrorCode>(error.code));
  }
  {
    std::lock_guard lock(mutex_);
    writer_ = writer;
  }
  if (config.audio) audio_ = std::make_unique<AudioTrackInput>(*config.audio, AudioTrackFormat::kAac);

  NSDictionary* specification =
      config.hardware
          ? @{(id)kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder : @YES}
          : @{
              (id)kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder : @NO,
              (id)kVTVideoEncoderSpecification_EncoderID : kSoftwareEncoderId,
            };
  OSStatus status = VTCompressionSessionCreate(
      nullptr, static_cast<int32_t>(config.size.width), static_cast<int32_t>(config.size.height),
      kCMVideoCodecType_H264, (__bridge CFDictionaryRef)specification, nullptr, nullptr,
      &VtVideoEncoder::OnEncoded, this, &session_);
  if (status != noErr) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Failed to create the H.264 encoder.", status);
  }
  NSDictionary* properties = @{
    (id)kVTCompressionPropertyKey_RealTime : @YES,
    (id)kVTCompressionPropertyKey_ProfileLevel : (id)kVTProfileLevel_H264_High_AutoLevel,
    (id)kVTCompressionPropertyKey_AllowFrameReordering : @NO,
    (id)kVTCompressionPropertyKey_AverageBitRate : @(config.bitrate),
    (id)kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration : @2,
    (id)kVTCompressionPropertyKey_ExpectedFrameRate : @(config.fps),
    (id)kVTCompressionPropertyKey_ColorPrimaries : (id)kCVImageBufferColorPrimaries_ITU_R_709_2,
    (id)kVTCompressionPropertyKey_TransferFunction : (id)kCVImageBufferTransferFunction_ITU_R_709_2,
    (id)kVTCompressionPropertyKey_YCbCrMatrix : (id)kCVImageBufferYCbCrMatrix_ITU_R_709_2,
  };
  status = VTSessionSetProperties(session_, (__bridge CFDictionaryRef)properties);
  if (status == noErr) {
    // AverageBitRate alone is a wish: on busy content the software encoder
    // wrote 6 times the target. At most 1.5 times it in any second keeps both
    // encoders near it and leaves room for key frames. Best effort.
    NSArray* limits = @[ @(static_cast<double>(config.bitrate) * kPeakFactor / 8), @1 ];
    VTSessionSetProperty(session_, kVTCompressionPropertyKey_DataRateLimits,
                         (__bridge CFArrayRef)limits);
    status = VTCompressionSessionPrepareToEncodeFrames(session_);
  }
  if (status != noErr) {
    Release();
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Failed to set up the H.264 encoder.", status);
  }

  CFBooleanRef hardware = nullptr;
  VTSessionCopyProperty(session_, kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,
                        nullptr, &hardware);
  info_.hardware = hardware == kCFBooleanTrue;
  if (hardware) CFRelease(hardware);
  CFStringRef encoder_id = nullptr;
  VTSessionCopyProperty(session_, kVTCompressionPropertyKey_EncoderID, nullptr, &encoder_id);
  info_.name = EncoderName((__bridge NSString*)encoder_id);
  if (encoder_id) CFRelease(encoder_id);
}

void VtVideoEncoder::WriteFrame(CVPixelBufferRef frame, int64_t timestamp_hns,
                                int64_t duration_hns) {
  {
    std::unique_lock lock(mutex_);
    if (!done_.wait_for(lock, kWriteTimeout,
                        [this] { return error_ || in_flight_ < kMaxInFlight; })) {
      FailLocked({ErrorCode::kRecordingFailed, "The H.264 encoder stopped answering.",
                  std::nullopt});
    }
    if (error_) throw RecorderErrorException(*error_);
    ++in_flight_;
  }
  const OSStatus status =
      VTCompressionSessionEncodeFrame(session_, frame, ToCMTime(timestamp_hns),
                                      ToCMTime(duration_hns), nullptr, nullptr, nullptr);
  if (status != noErr) {
    std::lock_guard lock(mutex_);
    --in_flight_;
    FailLocked({ErrorCode::kRecordingFailed, "Failed to encode a frame.", status});
    throw RecorderErrorException(*error_);
  }
}

void VtVideoEncoder::OnEncoded(void* encoder, void*, OSStatus status, VTEncodeInfoFlags,
                               CMSampleBufferRef sample) {
  static_cast<VtVideoEncoder*>(encoder)->Append(status, sample);
}

void VtVideoEncoder::Append(OSStatus status, CMSampleBufferRef sample) {
  @autoreleasepool {
    std::lock_guard lock(mutex_);
    --in_flight_;
    done_.notify_all();
    if (error_) return;
    if (status != noErr) {
      return FailLocked({ErrorCode::kRecordingFailed, "Failed to encode a frame.", status});
    }
    if (!sample) return;  // Dropped by the encoder.
    if (!input_) StartWriter(sample);
    if (error_) return;
    // In real time the input is ready at once; give it a moment if not.
    for (int i = 0; i < 1000 && !input_.readyForMoreMediaData &&
                    writer_.status == AVAssetWriterStatusWriting;
         ++i) {
      usleep(1000);
    }
    if (![input_ appendSampleBuffer:sample]) {
      NSError* error = writer_.error;
      FailLocked({ErrorCode::kRecordingFailed,
                  "Failed to write the video: " + Describe(error) + ".",
                  static_cast<PlatformErrorCode>(error.code)});
    }
  }
}

void VtVideoEncoder::StartWriter(CMSampleBufferRef first) {
  input_ = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeVideo
                                          outputSettings:nil
                                        sourceFormatHint:CMSampleBufferGetFormatDescription(first)];
  input_.expectsMediaDataInRealTime = YES;
  if (![writer_ canAddInput:input_]) {
    return FailLocked({ErrorCode::kRecordingFailed, "Failed to add the video to the MP4 file.",
                       std::nullopt});
  }
  [writer_ addInput:input_];
  if (audio_) {
    if (![writer_ canAddInput:audio_->input()]) {
      return FailLocked({ErrorCode::kRecordingFailed, "Failed to add the audio to the MP4 file.",
                         std::nullopt});
    }
    [writer_ addInput:audio_->input()];
  }
  if (![writer_ startWriting]) {
    NSError* error = writer_.error;
    return FailLocked({ErrorCode::kFileAccessDenied,
                       "Failed to write the MP4 file: " + Describe(error) + ".",
                       static_cast<PlatformErrorCode>(error.code)});
  }
  [writer_ startSessionAtSourceTime:kCMTimeZero];
  if (audio_) audio_->WriterStarted();  // Audio that came before the first video sample.
}

void VtVideoEncoder::WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) {
  if (!audio_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 "The MP4 file was opened without an audio track.");
  }
  audio_->WriteAudio(samples, frames, timestamp_hns);
}

void VtVideoEncoder::FailLocked(RecorderError error) {
  if (!error_) error_ = std::move(error);
  done_.notify_all();
}

void VtVideoEncoder::Finalize() {
  if (finalized_) return;
  finalized_ = true;
  if (session_) VTCompressionSessionCompleteFrames(session_, kCMTimeInvalid);
  Release();
  std::unique_lock lock(mutex_);
  if (!input_ || writer_.status != AVAssetWriterStatusWriting) {
    if (writer_.status == AVAssetWriterStatusWriting) [writer_ cancelWriting];
    throw RecorderErrorException(
        ErrorCode::kFinalizationFailed,
        error_ ? "Failed to finalize the MP4 file: " + error_->message
               : std::string("Failed to finalize the MP4 file: no frame was encoded."),
        error_ ? error_->hresult : std::nullopt);
  }
  [input_ markAsFinished];
  std::optional<RecorderError> audio_error;
  if (audio_) {
    try {
      audio_->Finish();
    } catch (const RecorderErrorException& e) {
      audio_error = e.error();
    }
  }
  dispatch_semaphore_t finished = dispatch_semaphore_create(0);
  [writer_ finishWritingWithCompletionHandler:^{
    dispatch_semaphore_signal(finished);
  }];
  dispatch_semaphore_wait(finished, DISPATCH_TIME_FOREVER);
  if (writer_.status != AVAssetWriterStatusCompleted) {
    NSError* error = writer_.error;
    throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                 "Failed to finalize the MP4 file: " + Describe(error) + ".",
                                 static_cast<PlatformErrorCode>(error.code));
  }
  // The file is complete, but a frame after the last WriteFrame() failed.
  if (error_) throw RecorderErrorException(*error_);
  if (audio_error) throw RecorderErrorException(*audio_error);
}

}  // namespace desktop_screen_recorder
