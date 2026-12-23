#include "sck_system_picker.h"

#import <CoreMedia/CoreMedia.h>

#include <string>
#include <utility>

#include "recorder_error.h"
#include "sck_capture.h"

using desktop_screen_recorder::SckSystemPicker;

// Passes the picker's answers on; the picker may be gone by then.
@interface DSRPickerObserver : NSObject <SCContentSharingPickerObserver>
@end

@implementation DSRPickerObserver {
  std::mutex _mutex;
  SckSystemPicker* _owner;
}

- (instancetype)initWithOwner:(SckSystemPicker*)owner {
  if ((self = [super init])) _owner = owner;
  return self;
}

- (void)detach {
  std::lock_guard lock(_mutex);
  _owner = nullptr;
}

- (void)contentSharingPicker:(SCContentSharingPicker*)picker
         didUpdateWithFilter:(SCContentFilter*)filter
                   forStream:(SCStream*)stream {
  std::lock_guard lock(_mutex);
  if (_owner && !stream) _owner->OnChosen(filter);
}

- (void)contentSharingPicker:(SCContentSharingPicker*)picker didCancelForStream:(SCStream*)stream {
  std::lock_guard lock(_mutex);
  if (_owner && !stream) _owner->OnCancelled();
}

- (void)contentSharingPickerStartDidFailWithError:(NSError*)error {
  std::lock_guard lock(_mutex);
  if (_owner) _owner->OnFailed(error);
}
@end

namespace desktop_screen_recorder {

namespace {

constexpr int64_t kProbeTimeoutNs = 3 * NSEC_PER_SEC;

void OnMainQueue(dispatch_block_t block) {
  if ([NSThread isMainThread]) {
    block();
  } else {
    dispatch_async(dispatch_get_main_queue(), block);
  }
}

// Shows or hides the picker's system UI. On the main thread.
void SetPickerActive(DSRPickerObserver* observer, bool active) {
  SCContentSharingPicker* picker = SCContentSharingPicker.sharedPicker;
  if (active) {
    SCContentSharingPickerConfiguration* configuration =
        [[SCContentSharingPickerConfiguration alloc] init];
    configuration.allowedPickerModes =
        SCContentSharingPickerModeSingleDisplay | SCContentSharingPickerModeSingleWindow;
    picker.defaultConfiguration = configuration;
    [picker addObserver:observer];
    picker.active = YES;
    [picker present];
  } else {
    [picker removeObserver:observer];
    picker.active = NO;
  }
}

}  // namespace

struct SckSystemPicker::Outcome {
  SCContentFilter* filter = nil;
  std::optional<RecorderError> error;
};

SckSystemPicker::SckSystemPicker() : observer_([[DSRPickerObserver alloc] initWithOwner:this]) {}

SckSystemPicker::~SckSystemPicker() {
  [observer_ detach];
  DSRPickerObserver* observer = observer_;
  OnMainQueue(^{
    [SCContentSharingPicker.sharedPicker removeObserver:observer];
  });
}

SCContentFilter* SckSystemPicker::Pick() {
  {
    std::lock_guard lock(mutex_);
    if (cancelled_) {
      throw RecorderErrorException(ErrorCode::kSelectionCancelled, "The recorder is closing.");
    }
    outcome_.reset();
    waiting_ = true;
  }
  DSRPickerObserver* observer = observer_;
  OnMainQueue(^{
    SetPickerActive(observer, true);
  });
  std::shared_ptr<Outcome> outcome;
  {
    std::unique_lock lock(mutex_);
    // The user may take as long as they like.
    answered_.wait(lock, [this] { return outcome_ != nullptr || cancelled_; });
    outcome = outcome_;
    waiting_ = false;
  }
  OnMainQueue(^{
    SetPickerActive(observer, false);
  });
  if (!outcome) {
    throw RecorderErrorException(ErrorCode::kSelectionCancelled, "The recorder is closing.");
  }
  if (outcome->error) throw RecorderErrorException(*outcome->error);
  return outcome->filter;
}

void SckSystemPicker::Cancel() {
  {
    std::lock_guard lock(mutex_);
    cancelled_ = true;
  }
  answered_.notify_all();
}

void SckSystemPicker::OnChosen(SCContentFilter* filter) {
  auto outcome = std::make_shared<Outcome>();
  outcome->filter = filter;
  Finish(std::move(outcome));
}

void SckSystemPicker::OnCancelled() {
  auto outcome = std::make_shared<Outcome>();
  outcome->error = RecorderError{ErrorCode::kSelectionCancelled,
                                 "The user closed the dialog without choosing.", std::nullopt};
  Finish(std::move(outcome));
}

void SckSystemPicker::OnFailed(NSError* error) {
  auto outcome = std::make_shared<Outcome>();
  outcome->error =
      SckError(error, ErrorCode::kCaptureUnavailable, "Failed to show the system's picker");
  Finish(std::move(outcome));
}

void SckSystemPicker::Finish(std::shared_ptr<Outcome> outcome) {
  {
    std::lock_guard lock(mutex_);
    if (!waiting_ || outcome_) return;  // An answer nobody asked for.
    outcome_ = std::move(outcome);
  }
  answered_.notify_all();
}

bool IsFilterCapturable(SCContentFilter* filter) {
  @autoreleasepool {
    SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
    configuration.width = 2;
    configuration.height = 2;
    configuration.minimumFrameInterval = CMTimeMake(1, 1);
    SCStream* stream = [[SCStream alloc] initWithFilter:filter
                                          configuration:configuration
                                               delegate:nil];
    __block bool started = false;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [stream startCaptureWithCompletionHandler:^(NSError* error) {
      started = error == nil;
      dispatch_semaphore_signal(done);
    }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, kProbeTimeoutNs)) != 0) {
      return false;
    }
    if (started) {
      dispatch_semaphore_t stopped = dispatch_semaphore_create(0);
      [stream stopCaptureWithCompletionHandler:^(NSError*) {
        dispatch_semaphore_signal(stopped);
      }];
      dispatch_semaphore_wait(stopped, dispatch_time(DISPATCH_TIME_NOW, kProbeTimeoutNs));
    }
    return started;
  }
}

}  // namespace desktop_screen_recorder
