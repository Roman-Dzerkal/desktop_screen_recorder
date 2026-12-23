// H.264 through a VTCompressionSession whose encoder is chosen explicitly;
// AVAssetWriter only puts the encoded samples into an MP4.
#ifndef DESKTOP_SCREEN_RECORDER_SPIKE_ENCODER_H_
#define DESKTOP_SCREEN_RECORDER_SPIKE_ENCODER_H_

#import <AVFoundation/AVFoundation.h>
#import <VideoToolbox/VideoToolbox.h>

#include <mutex>
#include <string>

class SpikeEncoder {
 public:
  ~SpikeEncoder() {
    if (session_) {
      VTCompressionSessionInvalidate(session_);
      CFRelease(session_);
    }
  }

  // |hardware|: the Apple hardware encoder, otherwise the software one.
  bool Open(NSString* path, int width, int height, int fps, int bitrate, bool hardware) {
    fps_ = fps;
    url_ = [NSURL fileURLWithPath:path];
    [[NSFileManager defaultManager] removeItemAtURL:url_ error:nil];
    NSDictionary* spec =
        hardware ? @{(id)kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder : @YES}
                 : @{
                     (id)kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder : @NO,
                     (id)kVTVideoEncoderSpecification_EncoderID :
                         @"com.apple.videotoolbox.videoencoder.h264",
                   };
    OSStatus status = VTCompressionSessionCreate(
        nullptr, width, height, kCMVideoCodecType_H264, (__bridge CFDictionaryRef)spec, nullptr,
        nullptr, &SpikeEncoder::OnEncoded, this, &session_);
    if (status != noErr) {
      printf("VTCompressionSessionCreate failed: %d\n", static_cast<int>(status));
      return false;
    }
    NSDictionary* properties = @{
      (id)kVTCompressionPropertyKey_RealTime : @YES,
      (id)kVTCompressionPropertyKey_ProfileLevel : (id)kVTProfileLevel_H264_High_AutoLevel,
      (id)kVTCompressionPropertyKey_AllowFrameReordering : @NO,
      (id)kVTCompressionPropertyKey_AverageBitRate : @(bitrate),
      (id)kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration : @2,
      (id)kVTCompressionPropertyKey_ExpectedFrameRate : @(fps),
      (id)kVTCompressionPropertyKey_ColorPrimaries : (id)kCVImageBufferColorPrimaries_ITU_R_709_2,
      (id)kVTCompressionPropertyKey_TransferFunction :
          (id)kCVImageBufferTransferFunction_ITU_R_709_2,
      (id)kVTCompressionPropertyKey_YCbCrMatrix : (id)kCVImageBufferYCbCrMatrix_ITU_R_709_2,
    };
    status = VTSessionSetProperties(session_, (__bridge CFDictionaryRef)properties);
    if (status != noErr) printf("VTSessionSetProperties: %d\n", static_cast<int>(status));
    CFBooleanRef using_hardware = nullptr;
    VTSessionCopyProperty(session_, kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,
                          nullptr, &using_hardware);
    is_hardware = using_hardware == kCFBooleanTrue;
    if (using_hardware) CFRelease(using_hardware);
    CFStringRef encoder_id = nullptr;
    VTSessionCopyProperty(session_, kVTCompressionPropertyKey_EncoderID, nullptr, &encoder_id);
    if (encoder_id) {
      encoder = [(__bridge NSString*)encoder_id UTF8String];
      CFRelease(encoder_id);
    }
    VTCompressionSessionPrepareToEncodeFrames(session_);
    return true;
  }

  void Encode(CVPixelBufferRef frame, int64_t index) {
    OSStatus status = VTCompressionSessionEncodeFrame(session_, frame, CMTimeMake(index, fps_),
                                                      CMTimeMake(1, fps_), nullptr, nullptr,
                                                      nullptr);
    if (status != noErr) ++errors;
  }

  bool Finish() {
    VTCompressionSessionCompleteFrames(session_, kCMTimeInvalid);
    std::lock_guard<std::mutex> lock(mutex_);
    if (!writer_) return false;
    [input_ markAsFinished];
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [writer_ finishWritingWithCompletionHandler:^{
      dispatch_semaphore_signal(done);
    }];
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    if (writer_.status != AVAssetWriterStatusCompleted) {
      printf("writer failed: %s\n", writer_.error.description.UTF8String);
      return false;
    }
    return true;
  }

  std::string encoder;
  bool is_hardware = false;
  long encoded = 0;
  long dropped = 0;  // The writer was not ready.
  long errors = 0;

 private:
  static void OnEncoded(void* refcon, void*, OSStatus status, VTEncodeInfoFlags,
                        CMSampleBufferRef sample) {
    auto* self = static_cast<SpikeEncoder*>(refcon);
    std::lock_guard<std::mutex> lock(self->mutex_);
    if (status != noErr || !sample) {
      ++self->errors;
      return;
    }
    if (!self->writer_) self->StartWriter(sample);
    if (self->input_.readyForMoreMediaData && [self->input_ appendSampleBuffer:sample]) {
      ++self->encoded;
    } else {
      ++self->dropped;
    }
  }

  void StartWriter(CMSampleBufferRef first) {
    NSError* error = nil;
    writer_ = [[AVAssetWriter alloc] initWithURL:url_ fileType:AVFileTypeMPEG4 error:&error];
    input_ = [[AVAssetWriterInput alloc]
         initWithMediaType:AVMediaTypeVideo
            outputSettings:nil
          sourceFormatHint:CMSampleBufferGetFormatDescription(first)];
    input_.expectsMediaDataInRealTime = YES;
    [writer_ addInput:input_];
    [writer_ startWriting];
    [writer_ startSessionAtSourceTime:CMSampleBufferGetPresentationTimeStamp(first)];
  }

  VTCompressionSessionRef session_ = nullptr;
  int fps_ = 30;
  NSURL* url_;
  std::mutex mutex_;
  AVAssetWriter* writer_;
  AVAssetWriterInput* input_;
};

#endif  // DESKTOP_SCREEN_RECORDER_SPIKE_ENCODER_H_
