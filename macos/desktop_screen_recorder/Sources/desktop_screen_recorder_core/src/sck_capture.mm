#include "sck_capture.h"

#import <CoreMedia/CoreMedia.h>

#include <mutex>
#include <string>
#include <utility>

namespace desktop_screen_recorder {

namespace {

constexpr int64_t kStopTimeoutNs = 5 * NSEC_PER_SEC;

// Errors after which the content is gone rather than broken.
bool MeansClosed(NSError* error) {
  if (![error.domain isEqualToString:SCStreamErrorDomain]) return false;
  switch (error.code) {
    case SCStreamErrorNoCaptureSource:  // The display or window went away.
    case SCStreamErrorUserStopped:      // Stopped in the system's menu.
    case -3821:                         // SCStreamErrorSystemStoppedStream (macOS 15).
      return true;
    default:
      return false;
  }
}

}  // namespace

// What the stream's callbacks may touch; shared with the Objective-C output
// object, which can outlive the capture by a callback in flight.
struct SckCapture::State {
  std::mutex mutex;  // Held while a handler runs, so Stop() waits for it.
  bool active = false;
  ICaptureSource::FrameHandler on_frame;
  ICaptureSource::ErrorHandler on_error;
  ICaptureSource::ClosedHandler on_closed;

  void Frame(CVPixelBufferRef pixels) {
    std::lock_guard lock(mutex);
    if (active) on_frame({pixels});
  }

  void Ended(NSError* error) {
    std::lock_guard lock(mutex);
    if (!active) return;
    active = false;  // Nothing follows.
    if (MeansClosed(error)) {
      if (on_closed) on_closed();
    } else if (on_error) {
      on_error(SckError(error, ErrorCode::kCaptureUnavailable, "The screen capture stopped"));
    }
  }
};

}  // namespace desktop_screen_recorder

using desktop_screen_recorder::SckCapture;

@interface DSRStreamOutput : NSObject <SCStreamOutput, SCStreamDelegate>
- (instancetype)initWithState:(std::shared_ptr<SckCapture::State>)state;
@end

@implementation DSRStreamOutput {
  std::shared_ptr<SckCapture::State> _state;
}

- (instancetype)initWithState:(std::shared_ptr<SckCapture::State>)state {
  if ((self = [super init])) _state = std::move(state);
  return self;
}

- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type {
  if (type != SCStreamOutputTypeScreen) return;
  NSArray* attachments =
      (__bridge NSArray*)CMSampleBufferGetSampleAttachmentsArray(sampleBuffer, false);
  const auto status = static_cast<SCFrameStatus>(
      [attachments.firstObject[SCStreamFrameInfoStatus] integerValue]);
  CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sampleBuffer);
  // Idle, blank and suspended frames carry no new picture: the session
  // repeats the last one.
  if (status == SCFrameStatusComplete && pixels) _state->Frame(pixels);
}

- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error {
  _state->Ended(error);
}

@end

namespace desktop_screen_recorder {

RecorderError SckError(NSError* error, ErrorCode otherwise, const char* what) {
  const bool declined = [error.domain isEqualToString:SCStreamErrorDomain] &&
                        error.code == SCStreamErrorUserDeclined;
  std::string message = std::string(what) + ": " +
                        (error.localizedDescription.UTF8String ?: "unknown error") + ".";
  if (declined) {
    message += " Allow the app to record the screen in System Settings > Privacy & Security > "
               "Screen & System Audio Recording.";
  }
  return {declined ? ErrorCode::kPermissionDenied : otherwise, std::move(message),
          static_cast<PlatformErrorCode>(error.code)};
}

SckCapture::SckCapture(SCContentFilter* filter, SCStreamConfiguration* configuration)
    : filter_(filter),
      configuration_(configuration),
      state_(std::make_shared<State>()),
      queue_(dispatch_queue_create("desktop_screen_recorder.capture", DISPATCH_QUEUE_SERIAL)) {}

SckCapture::~SckCapture() { Stop(); }

void SckCapture::Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) {
  {
    std::lock_guard lock(state_->mutex);
    state_->on_frame = std::move(on_frame);
    state_->on_error = std::move(on_error);
    state_->on_closed = std::move(on_closed);
    state_->active = true;
  }
  DSRStreamOutput* output = [[DSRStreamOutput alloc] initWithState:state_];
  SCStream* stream = [[SCStream alloc] initWithFilter:filter_
                                        configuration:configuration_
                                             delegate:output];
  NSError* error = nil;
  if (![stream addStreamOutput:output type:SCStreamOutputTypeScreen sampleHandlerQueue:queue_
                         error:&error]) {
    Stop();
    throw RecorderErrorException(
        SckError(error, ErrorCode::kCaptureUnavailable, "Failed to set up the screen capture"));
  }
  __block NSError* start_error = nil;
  dispatch_semaphore_t started = dispatch_semaphore_create(0);
  [stream startCaptureWithCompletionHandler:^(NSError* e) {
    start_error = e;
    dispatch_semaphore_signal(started);
  }];
  if (dispatch_semaphore_wait(started, dispatch_time(DISPATCH_TIME_NOW, kStopTimeoutNs)) != 0) {
    start_error = [NSError errorWithDomain:SCStreamErrorDomain
                                      code:SCStreamErrorFailedToStart
                                  userInfo:@{NSLocalizedDescriptionKey : @"no answer in 5 s"}];
  }
  stream_ = stream;
  output_ = output;
  if (start_error) {
    Stop();
    throw RecorderErrorException(
        SckError(start_error, ErrorCode::kCaptureUnavailable, "Failed to start the screen capture"));
  }
}

void SckCapture::Stop() {
  {
    // Waits for a handler that is running; none runs afterwards.
    std::lock_guard lock(state_->mutex);
    state_->active = false;
    state_->on_frame = nullptr;
    state_->on_error = nullptr;
    state_->on_closed = nullptr;
  }
  if (!stream_) return;
  dispatch_semaphore_t stopped = dispatch_semaphore_create(0);
  [stream_ stopCaptureWithCompletionHandler:^(NSError*) {
    dispatch_semaphore_signal(stopped);
  }];
  // A stream that already ended answers with an error, or not at all.
  dispatch_semaphore_wait(stopped, dispatch_time(DISPATCH_TIME_NOW, kStopTimeoutNs));
  [stream_ removeStreamOutput:output_ type:SCStreamOutputTypeScreen error:nil];
  dispatch_sync(queue_, ^{
                });  // Lets frames in flight return.
  stream_ = nil;
  output_ = nil;
}

}  // namespace desktop_screen_recorder
