#include "sck_frame_grabber.h"

#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <utility>

#include "cg_image.h"
#include "resolution_policy.h"
#include "sck_capture.h"

namespace desktop_screen_recorder {

namespace {

constexpr int64_t kTimeoutNs = 3 * NSEC_PER_SEC;

}  // namespace

SckFrameGrabber::SckFrameGrabber(SckContentPlanner planner) : planner_(std::move(planner)) {}

BgraImage SckFrameGrabber::Grab(const CaptureTarget& target, bool show_cursor,
                                VideoResolution resolution) {
  @autoreleasepool {
    const ContentPlan plan = planner_.Plan(target);
    const VideoSize size = FitResolution(plan.size.width, plan.size.height, resolution);
    SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
    configuration.width = size.width;
    configuration.height = size.height;
    configuration.pixelFormat = kCVPixelFormatType_32BGRA;
    configuration.colorSpaceName = kCGColorSpaceSRGB;
    configuration.showsCursor = show_cursor;
    configuration.preservesAspectRatio = YES;
    configuration.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
    const CGRect source = plan.SourceRect(plan.size.width, plan.size.height);
    if (!CGRectIsNull(source)) configuration.sourceRect = source;

    __block CGImageRef image = nullptr;
    __block NSError* error = nil;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [SCScreenshotManager captureImageWithFilter:plan.filter
                                  configuration:configuration
                              completionHandler:^(CGImageRef result, NSError* e) {
                                if (result) CGImageRetain(result);
                                image = result;
                                error = e;
                                dispatch_semaphore_signal(done);
                              }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, kTimeoutNs)) != 0) {
      // The handler may still come; it releases nothing then, so the image
      // is leaked once rather than freed twice.
      throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                   "The screenshot did not arrive within 3 s.");
    }
    const auto owned = CfPtr<CGImageRef>::Adopt(image);
    if (!owned) {
      throw RecorderErrorException(
          SckError(error, ErrorCode::kCaptureUnavailable, "Failed to take the screenshot"));
    }
    return ToBgraImage(owned.get(), size.width, size.height);
  }
}

}  // namespace desktop_screen_recorder
