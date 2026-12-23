#include "sck_system_audio_source.h"

#import <CoreGraphics/CoreGraphics.h>
#import <CoreMedia/CoreMedia.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "audio_heartbeat.h"
#include "media_clock.h"
#include "pcm_sample_reader.h"
#include "sck_capture.h"
#include "shareable_content.h"

namespace desktop_screen_recorder {

namespace {

constexpr int64_t kTimeoutNs = 5 * NSEC_PER_SEC;

}  // namespace

// What the stream's callbacks may touch; shared with the Objective-C output
// object, which can outlive the source by a callback in flight.
struct SckSystemAudioSource::State {
  std::mutex mutex;  // Held while a handler runs, so Stop() waits for it.
  bool active = false;
  PacketHandler on_packet;
  ErrorHandler on_error;
  std::vector<float> samples;  // Used on the queue only.

  dispatch_queue_t queue =
      dispatch_queue_create("desktop_screen_recorder.system_audio", DISPATCH_QUEUE_SERIAL);
  SCStream* stream = nil;
  id output = nil;
  std::optional<AudioHeartbeat> heartbeat;

  void Audio(CMSampleBufferRef sample) {
    const uint32_t frames = ReadStereoFloat(sample, samples);
    if (frames == 0) return;
    const int64_t time = PresentationTimeHns(sample);
    std::lock_guard lock(mutex);
    if (active) on_packet({samples.data(), frames, time, false});
  }

  void Beat() {
    std::lock_guard lock(mutex);
    if (active) on_packet({nullptr, 0, MonotonicNowHns(), true});
  }

  void Ended(NSError* error) {
    std::lock_guard lock(mutex);
    if (!active) return;
    active = false;
    if (on_error) {
      on_error(SckError(error, ErrorCode::kAudioUnavailable, "The system audio capture stopped"));
    }
  }
};

}  // namespace desktop_screen_recorder

using desktop_screen_recorder::SckSystemAudioSource;

@interface DSRSystemAudioOutput : NSObject <SCStreamOutput, SCStreamDelegate>
- (instancetype)initWithState:(std::shared_ptr<SckSystemAudioSource::State>)state;
@end

@implementation DSRSystemAudioOutput {
  std::shared_ptr<SckSystemAudioSource::State> _state;
}

- (instancetype)initWithState:(std::shared_ptr<SckSystemAudioSource::State>)state {
  if ((self = [super init])) _state = std::move(state);
  return self;
}

- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type {
  // The 2x2 pictures are taken only because a stream needs a screen output.
  if (type == SCStreamOutputTypeAudio) _state->Audio(sampleBuffer);
}

- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error {
  _state->Ended(error);
}

@end

namespace desktop_screen_recorder {

SckSystemAudioSource::SckSystemAudioSource() : state_(std::make_shared<State>()) {}

SckSystemAudioSource::~SckSystemAudioSource() { Stop(); }

void SckSystemAudioSource::Start(PacketHandler on_packet, ErrorHandler on_error) {
  @autoreleasepool {
    // Throws kPermissionDenied without the Screen Recording permission.
    SCShareableContent* content = GetShareableContent();
    SCDisplay* display = nil;
    for (SCDisplay* d in content.displays) {
      if (d.displayID == CGMainDisplayID()) display = d;
    }
    if (!display) display = content.displays.firstObject;
    if (!display) {
      throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                   "No display to capture the system audio from.");
    }
    SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display
                                                      excludingWindows:@[]];
    SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
    configuration.width = 2;
    configuration.height = 2;
    configuration.minimumFrameInterval = CMTimeMake(1, 1);
    configuration.queueDepth = 3;
    configuration.showsCursor = NO;
    configuration.capturesAudio = YES;
    configuration.sampleRate = 48000;
    configuration.channelCount = 2;
    configuration.excludesCurrentProcessAudio = NO;

    {
      std::lock_guard lock(state_->mutex);
      state_->on_packet = std::move(on_packet);
      state_->on_error = std::move(on_error);
      state_->active = true;
    }
    DSRSystemAudioOutput* output = [[DSRSystemAudioOutput alloc] initWithState:state_];
    SCStream* stream = [[SCStream alloc] initWithFilter:filter
                                          configuration:configuration
                                               delegate:output];
    state_->stream = stream;
    state_->output = output;
    NSError* error = nil;
    if (![stream addStreamOutput:output
                            type:SCStreamOutputTypeScreen
              sampleHandlerQueue:state_->queue
                           error:&error] ||
        ![stream addStreamOutput:output
                            type:SCStreamOutputTypeAudio
              sampleHandlerQueue:state_->queue
                           error:&error]) {
      Stop();
      throw RecorderErrorException(
          SckError(error, ErrorCode::kAudioUnavailable, "Failed to set up the system audio"));
    }
    __block NSError* start_error = nil;
    dispatch_semaphore_t started = dispatch_semaphore_create(0);
    [stream startCaptureWithCompletionHandler:^(NSError* e) {
      start_error = e;
      dispatch_semaphore_signal(started);
    }];
    if (dispatch_semaphore_wait(started, dispatch_time(DISPATCH_TIME_NOW, kTimeoutNs)) != 0) {
      start_error = [NSError errorWithDomain:SCStreamErrorDomain
                                        code:SCStreamErrorFailedToStart
                                    userInfo:@{NSLocalizedDescriptionKey : @"no answer in 5 s"}];
    }
    if (start_error) {
      Stop();
      throw RecorderErrorException(
          SckError(start_error, ErrorCode::kAudioUnavailable, "Failed to start the system audio"));
    }
    std::weak_ptr<State> weak = state_;
    state_->heartbeat.emplace(state_->queue, [weak] {
      if (auto state = weak.lock()) state->Beat();
    });
  }
}

void SckSystemAudioSource::Stop() {
  @autoreleasepool {
    {
      std::lock_guard lock(state_->mutex);
      state_->active = false;
      state_->on_packet = nullptr;
      state_->on_error = nullptr;
    }
    state_->heartbeat.reset();
    SCStream* stream = state_->stream;
    if (!stream) return;
    dispatch_semaphore_t stopped = dispatch_semaphore_create(0);
    [stream stopCaptureWithCompletionHandler:^(NSError*) {
      dispatch_semaphore_signal(stopped);
    }];
    dispatch_semaphore_wait(stopped, dispatch_time(DISPATCH_TIME_NOW, kTimeoutNs));
    [stream removeStreamOutput:state_->output type:SCStreamOutputTypeScreen error:nil];
    [stream removeStreamOutput:state_->output type:SCStreamOutputTypeAudio error:nil];
    dispatch_sync(state_->queue, ^{
                  });  // Lets buffers in flight return.
    state_->stream = nil;
    state_->output = nil;
  }
}

}  // namespace desktop_screen_recorder
