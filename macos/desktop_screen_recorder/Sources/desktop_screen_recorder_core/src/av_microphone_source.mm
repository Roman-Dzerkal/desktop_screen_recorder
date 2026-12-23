#include "av_microphone_source.h"

#import <AVFoundation/AVFoundation.h>

#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "audio_heartbeat.h"
#include "media_clock.h"
#include "pcm_sample_reader.h"

namespace desktop_screen_recorder {

namespace {

AVCaptureDevice* FindDevice(const std::string& id) {
  if (id.empty()) return [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeAudio];
  AVCaptureDevice* device =
      [AVCaptureDevice deviceWithUniqueID:[NSString stringWithUTF8String:id.c_str()]];
  return device.connected ? device : nil;
}

RecorderError OpenError(NSError* error) {
  return {ErrorCode::kAudioUnavailable,
          std::string("Failed to open the microphone: ") +
              (error.localizedDescription.UTF8String ?: "unknown error") + ".",
          static_cast<PlatformErrorCode>(error.code)};
}

}  // namespace

// Shared with the Objective-C delegate and the notification blocks, which
// can outlive the source by a callback in flight.
struct AvMicrophoneSource::State {
  std::mutex mutex;  // Held while a handler runs, so Stop() waits for it.
  bool active = false;
  PacketHandler on_packet;
  ErrorHandler on_error;
  std::vector<float> samples;  // Used on |data_queue| only.

  dispatch_queue_t data_queue =
      dispatch_queue_create("desktop_screen_recorder.microphone", DISPATCH_QUEUE_SERIAL);
  // Changes of the session's input (unplugged, back) run here.
  dispatch_queue_t session_queue =
      dispatch_queue_create("desktop_screen_recorder.microphone_session", DISPATCH_QUEUE_SERIAL);
  std::string device_id;
  AVCaptureSession* session = nil;
  AVCaptureDeviceInput* input = nil;  // nil while the device is unplugged.
  id delegate = nil;
  NSArray* observers = nil;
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

  void Fail(RecorderError error) {
    std::lock_guard lock(mutex);
    if (!active) return;
    active = false;
    if (on_error) on_error(error);
  }

  // On |session_queue|.
  void Disconnected(AVCaptureDevice* device) {
    if (!input || ![input.device.uniqueID isEqualToString:device.uniqueID]) return;
    [session beginConfiguration];
    [session removeInput:input];
    input = nil;
    [session commitConfiguration];
    if (device_id.empty()) Connect();  // The new default one, if any.
  }

  // On |session_queue|. Uses the device again (or the new default one).
  void Connect() {
    if (input) return;
    AVCaptureDevice* device = FindDevice(device_id);
    if (!device) return;
    NSError* error = nil;
    AVCaptureDeviceInput* next = [AVCaptureDeviceInput deviceInputWithDevice:device error:&error];
    if (!next) return;  // Tried again at the next connection.
    [session beginConfiguration];
    if ([session canAddInput:next]) {
      [session addInput:next];
      input = next;
    }
    [session commitConfiguration];
    if (!session.running) [session startRunning];
  }
};

}  // namespace desktop_screen_recorder

using desktop_screen_recorder::AvMicrophoneSource;

@interface DSRMicrophoneDelegate : NSObject <AVCaptureAudioDataOutputSampleBufferDelegate>
- (instancetype)initWithState:(std::shared_ptr<AvMicrophoneSource::State>)state;
@end

@implementation DSRMicrophoneDelegate {
  std::shared_ptr<AvMicrophoneSource::State> _state;
}

- (instancetype)initWithState:(std::shared_ptr<AvMicrophoneSource::State>)state {
  if ((self = [super init])) _state = std::move(state);
  return self;
}

- (void)captureOutput:(AVCaptureOutput*)output
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
           fromConnection:(AVCaptureConnection*)connection {
  _state->Audio(sampleBuffer);
}

@end

namespace desktop_screen_recorder {

AvMicrophoneSource::AvMicrophoneSource(std::string device_id)
    : device_id_(std::move(device_id)), state_(std::make_shared<State>()) {
  state_->device_id = device_id_;
}

AvMicrophoneSource::~AvMicrophoneSource() { Stop(); }

void AvMicrophoneSource::Start(PacketHandler on_packet, ErrorHandler on_error) {
  @autoreleasepool {
    AVCaptureDevice* device = FindDevice(device_id_);
    if (!device) {
      throw RecorderErrorException(ErrorCode::kAudioDeviceNotFound,
                                   device_id_.empty() ? "There is no microphone to record."
                                                      : "The microphone was not found.");
    }
    NSError* error = nil;
    AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice:device error:&error];
    if (!input) throw RecorderErrorException(OpenError(error));

    AVCaptureSession* session = [[AVCaptureSession alloc] init];
    AVCaptureAudioDataOutput* output = [[AVCaptureAudioDataOutput alloc] init];
    output.audioSettings = @{
      AVFormatIDKey : @(kAudioFormatLinearPCM),
      AVSampleRateKey : @48000,
      AVNumberOfChannelsKey : @2,
      AVLinearPCMBitDepthKey : @32,
      AVLinearPCMIsFloatKey : @YES,
      AVLinearPCMIsNonInterleaved : @NO,
      AVLinearPCMIsBigEndianKey : @NO,
    };
    DSRMicrophoneDelegate* delegate = [[DSRMicrophoneDelegate alloc] initWithState:state_];
    [output setSampleBufferDelegate:delegate queue:state_->data_queue];
    [session beginConfiguration];
    if (![session canAddInput:input] || ![session canAddOutput:output]) {
      [session commitConfiguration];
      throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                   "The microphone cannot be recorded.");
    }
    [session addInput:input];
    [session addOutput:output];
    [session commitConfiguration];

    {
      std::lock_guard lock(state_->mutex);
      state_->on_packet = std::move(on_packet);
      state_->on_error = std::move(on_error);
      state_->active = true;
    }
    state_->session = session;
    state_->input = input;
    state_->delegate = delegate;

    std::weak_ptr<State> weak = state_;
    NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    auto on_session_queue = [weak](void (^work)(State&)) {
      if (auto state = weak.lock()) {
        dispatch_async(state->session_queue, ^{
          if (auto s = weak.lock()) work(*s);
        });
      }
    };
    state_->observers = @[
      [center addObserverForName:AVCaptureDeviceWasDisconnectedNotification
                          object:nil
                           queue:nil
                      usingBlock:^(NSNotification* note) {
                        AVCaptureDevice* gone = note.object;
                        on_session_queue(^(State& s) {
                          s.Disconnected(gone);
                        });
                      }],
      [center addObserverForName:AVCaptureDeviceWasConnectedNotification
                          object:nil
                           queue:nil
                      usingBlock:^(NSNotification*) {
                        on_session_queue(^(State& s) {
                          s.Connect();
                        });
                      }],
      [center addObserverForName:AVCaptureSessionRuntimeErrorNotification
                          object:session
                           queue:nil
                      usingBlock:^(NSNotification* note) {
                        NSError* e = note.userInfo[AVCaptureSessionErrorKey];
                        on_session_queue(^(State& s) {
                          // An unplugged device is silence, not a failure.
                          if (s.input && s.input.device.connected) {
                            s.Fail({ErrorCode::kAudioUnavailable,
                                    std::string("The microphone stopped: ") +
                                        (e.localizedDescription.UTF8String ?: "unknown error") +
                                        ".",
                                    static_cast<PlatformErrorCode>(e.code)});
                          }
                        });
                      }],
    ];

    __block bool running = false;
    dispatch_sync(state_->session_queue, ^{
      [session startRunning];  // Blocks until the device is open.
      running = session.running;
    });
    if (!running) {
      Stop();
      throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                   "Failed to start the microphone.");
    }
    state_->heartbeat.emplace(state_->data_queue, [weak] {
      if (auto state = weak.lock()) state->Beat();
    });
  }
}

void AvMicrophoneSource::Stop() {
  @autoreleasepool {
    {
      std::lock_guard lock(state_->mutex);
      state_->active = false;
      state_->on_packet = nullptr;
      state_->on_error = nullptr;
    }
    state_->heartbeat.reset();
    for (id observer in state_->observers) {
      [NSNotificationCenter.defaultCenter removeObserver:observer];
    }
    state_->observers = nil;
    if (!state_->session) return;
    auto state = state_;
    dispatch_sync(state_->session_queue, ^{
      [state->session stopRunning];
      state->session = nil;
      state->input = nil;
    });
    dispatch_sync(state_->data_queue, ^{
                  });  // Lets buffers in flight return.
    state_->delegate = nil;
  }
}

}  // namespace desktop_screen_recorder
