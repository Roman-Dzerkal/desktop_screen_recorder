// A ScreenCaptureKit stream that keeps the newest complete frame and counts
// what it receives.
#ifndef DESKTOP_SCREEN_RECORDER_SPIKE_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_SPIKE_CAPTURE_H_

#import <CoreMedia/CoreMedia.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <os/lock.h>

#include <algorithm>
#include <vector>

#include "spike_utils.h"

@interface SpikeCapture : NSObject <SCStreamOutput, SCStreamDelegate>
// Starts the stream; returns nil on success, otherwise the error.
- (NSError*)startWithFilter:(SCContentFilter*)filter
              configuration:(SCStreamConfiguration*)configuration;
- (void)stop;
// The newest complete frame, retained (+1), or NULL.
- (CVPixelBufferRef)copyLatest;
// Waits until a complete frame has arrived.
- (BOOL)waitForFrame:(double)seconds;
- (void)printReport;
@property(nonatomic, readonly) NSError* stopError;
@end

@implementation SpikeCapture {
  SCStream* _stream;
  dispatch_queue_t _queue;
  os_unfair_lock _lock;
  CVPixelBufferRef _latest;
  long _complete;
  long _idle;
  long _other;
  std::vector<double> _lagMs;  // Host time now minus the frame's time.
  NSDictionary* _firstAttachments;
  NSError* _stopError;
}

- (instancetype)init {
  if ((self = [super init])) {
    _queue = dispatch_queue_create("spike.capture", DISPATCH_QUEUE_SERIAL);
    _lock = OS_UNFAIR_LOCK_INIT;
  }
  return self;
}

- (void)dealloc {
  if (_latest) CVPixelBufferRelease(_latest);
}

- (NSError*)startWithFilter:(SCContentFilter*)filter
              configuration:(SCStreamConfiguration*)configuration {
  _stream = [[SCStream alloc] initWithFilter:filter configuration:configuration delegate:self];
  NSError* error = nil;
  if (![_stream addStreamOutput:self type:SCStreamOutputTypeScreen sampleHandlerQueue:_queue
                          error:&error]) {
    return error;
  }
  __block NSError* startError = nil;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [_stream startCaptureWithCompletionHandler:^(NSError* e) {
    startError = e;
    dispatch_semaphore_signal(done);
  }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  return startError;
}

- (void)stop {
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [_stream stopCaptureWithCompletionHandler:^(NSError*) {
    dispatch_semaphore_signal(done);
  }];
  dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
}

- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error {
  os_unfair_lock_lock(&_lock);
  _stopError = error;
  os_unfair_lock_unlock(&_lock);
  printf("stream stopped: %s (code %ld)\n", error.localizedDescription.UTF8String,
         static_cast<long>(error.code));
}

- (NSError*)stopError {
  os_unfair_lock_lock(&_lock);
  NSError* error = _stopError;
  os_unfair_lock_unlock(&_lock);
  return error;
}

- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type {
  if (type != SCStreamOutputTypeScreen) return;
  NSArray* attachmentsArray = (__bridge NSArray*)CMSampleBufferGetSampleAttachmentsArray(
      sampleBuffer, false);
  NSDictionary* attachments = attachmentsArray.firstObject;
  const auto status =
      static_cast<SCFrameStatus>([attachments[SCStreamFrameInfoStatus] integerValue]);
  CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sampleBuffer);
  os_unfair_lock_lock(&_lock);
  if (status == SCFrameStatusComplete && pixels) {
    ++_complete;
    if (!_firstAttachments) _firstAttachments = attachments;
    const double frame_time = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sampleBuffer));
    _lagMs.push_back((spike::HostNow() - frame_time) * 1000);
    if (_latest) CVPixelBufferRelease(_latest);
    _latest = CVPixelBufferRetain(pixels);
  } else if (status == SCFrameStatusIdle) {
    ++_idle;
  } else {
    ++_other;
  }
  os_unfair_lock_unlock(&_lock);
}

- (CVPixelBufferRef)copyLatest {
  os_unfair_lock_lock(&_lock);
  CVPixelBufferRef result = _latest ? CVPixelBufferRetain(_latest) : nullptr;
  os_unfair_lock_unlock(&_lock);
  return result;
}

- (BOOL)waitForFrame:(double)seconds {
  const double deadline = spike::HostNow() + seconds;
  while (spike::HostNow() < deadline) {
    CVPixelBufferRef frame = [self copyLatest];
    if (frame) {
      CVPixelBufferRelease(frame);
      return YES;
    }
    usleep(10000);
  }
  return NO;
}

- (void)printReport {
  os_unfair_lock_lock(&_lock);
  std::vector<double> lag = _lagMs;
  printf("capture: %ld complete, %ld idle, %ld other frames\n", _complete, _idle, _other);
  if (_firstAttachments) {
    printf("  first frame: scale %.2f, content scale %.2f, content rect %s\n",
           [_firstAttachments[SCStreamFrameInfoScaleFactor] doubleValue],
           [_firstAttachments[SCStreamFrameInfoContentScale] doubleValue],
           [_firstAttachments[SCStreamFrameInfoContentRect] description].UTF8String);
  }
  os_unfair_lock_unlock(&_lock);
  if (!lag.empty()) {
    std::sort(lag.begin(), lag.end());
    printf("  frame age at arrival (host clock): min %.1f, median %.1f, max %.1f ms\n",
           lag.front(), lag[lag.size() / 2], lag.back());
  }
}
@end

#endif  // DESKTOP_SCREEN_RECORDER_SPIKE_CAPTURE_H_
