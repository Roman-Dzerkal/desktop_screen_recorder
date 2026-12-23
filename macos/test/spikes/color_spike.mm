// Experiment: does ScreenCaptureKit deliver BT.709 studio-range NV12 whose
// colors match the BT.709 formula, also after the H.264 encoder and decoder?
// Which colorSpaceName gives that?
//
//   color_spike [space=709|srgb|p3|none]
//
// Shows a borderless window of color patches drawn in sRGB (and one Display
// P3 red outside sRGB) and compares Y, Cb and Cr at their centers with the
// values that the BT.709 formula gives for the sRGB values.
#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "spike_capture.h"
#include "spike_encoder.h"
#include "spike_utils.h"

namespace {

struct Patch {
  const char* name;
  double r, g, b;  // sRGB, 0..1.
  bool p3 = false;  // Drawn as Display P3; the expected values are not exact.
};

const std::vector<Patch> kPatches = {
    {"red", 1, 0, 0},           {"green", 0, 1, 0},         {"blue", 0, 0, 1},
    {"white", 1, 1, 1},         {"black", 0, 0, 0},         {"gray50", 0.5, 0.5, 0.5},
    {"orange", 0.8, 0.6, 0.2},  {"teal", 0.1, 0.5, 0.45},   {"p3 red", 1, 0, 0, true},
};
constexpr int kPatchPoints = 80;

struct Ycc {
  double y, cb, cr;
};

Ycc Expected(const Patch& p) {
  const double y = 0.2126 * p.r + 0.7152 * p.g + 0.0722 * p.b;
  return {16 + 219 * y, 128 + 224 * (p.b - y) / 1.8556, 128 + 224 * (p.r - y) / 1.5748};
}

// Average over a box around the center of patch |index| of an NV12 frame.
Ycc Sample(CVPixelBufferRef frame, size_t index) {
  CVPixelBufferLockBaseAddress(frame, kCVPixelBufferLock_ReadOnly);
  const size_t width = CVPixelBufferGetWidthOfPlane(frame, 0);
  const size_t patch = width / kPatches.size();
  const size_t cx = patch * index + patch / 2;
  const size_t cy = CVPixelBufferGetHeightOfPlane(frame, 0) / 2;
  const auto* luma = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(frame, 0));
  const auto* chroma = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(frame, 1));
  const size_t luma_stride = CVPixelBufferGetBytesPerRowOfPlane(frame, 0);
  const size_t chroma_stride = CVPixelBufferGetBytesPerRowOfPlane(frame, 1);
  double y = 0, cb = 0, cr = 0;
  int n = 0;
  for (size_t row = cy - 8; row < cy + 8; row += 2) {
    for (size_t col = cx - 8; col < cx + 8; col += 2) {
      y += luma[row * luma_stride + col];
      cb += chroma[(row / 2) * chroma_stride + (col / 2) * 2];
      cr += chroma[(row / 2) * chroma_stride + (col / 2) * 2 + 1];
      ++n;
    }
  }
  CVPixelBufferUnlockBaseAddress(frame, kCVPixelBufferLock_ReadOnly);
  return {y / n, cb / n, cr / n};
}

// Prints every patch; returns the largest error of the sRGB patches.
double Compare(const char* what, CVPixelBufferRef frame) {
  printf("%s (%zux%zu, %s):\n", what, CVPixelBufferGetWidth(frame), CVPixelBufferGetHeight(frame),
         [(NSString*)CFBridgingRelease(CVBufferCopyAttachment(
             frame, kCVImageBufferYCbCrMatrixKey, nullptr)) UTF8String] ?: "no matrix");
  double worst = 0;
  for (size_t i = 0; i < kPatches.size(); ++i) {
    const Ycc got = Sample(frame, i);
    const Ycc want = Expected(kPatches[i]);
    const double error = std::max({std::abs(got.y - want.y), std::abs(got.cb - want.cb),
                                   std::abs(got.cr - want.cr)});
    if (!kPatches[i].p3) worst = std::max(worst, error);
    printf("  %-7s Y %6.1f/%6.1f  Cb %6.1f/%6.1f  Cr %6.1f/%6.1f  error %4.1f%s\n",
           kPatches[i].name, got.y, want.y, got.cb, want.cb, got.cr, want.cr, error,
           kPatches[i].p3 ? " (P3, outside sRGB)" : "");
  }
  printf("  largest error of the sRGB patches: %.1f\n", worst);
  return worst;
}

// The last frame of a video, as NV12 studio range.
CVPixelBufferRef DecodeLastFrame(NSString* path) {
  AVURLAsset* asset = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:path]];
  NSError* error = nil;
  AVAssetReader* reader = [[AVAssetReader alloc] initWithAsset:asset error:&error];
  __block AVAssetTrack* track = nil;
  dispatch_semaphore_t done = dispatch_semaphore_create(0);
  [asset loadTracksWithMediaType:AVMediaTypeVideo
               completionHandler:^(NSArray<AVAssetTrack*>* tracks, NSError*) {
                 track = tracks.firstObject;
                 dispatch_semaphore_signal(done);
               }];
  dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
  if (!reader || !track) return nullptr;
  AVAssetReaderTrackOutput* output = [[AVAssetReaderTrackOutput alloc]
      initWithTrack:track
     outputSettings:@{
       (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
     }];
  [reader addOutput:output];
  [reader startReading];
  CVPixelBufferRef last = nullptr;
  while (CMSampleBufferRef sample = [output copyNextSampleBuffer]) {
    if (CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sample)) {
      if (last) CVPixelBufferRelease(last);
      last = CVPixelBufferRetain(pixels);
    }
    CFRelease(sample);
  }
  return last;
}

CFStringRef ColorSpace(const std::string& name) {
  if (name == "srgb") return kCGColorSpaceSRGB;
  if (name == "p3") return kCGColorSpaceDisplayP3;
  if (name == "none") return nullptr;
  return kCGColorSpaceITUR_709;
}

NSWindow* g_window;

}  // namespace

@interface PatchView : NSView
@end

@implementation PatchView
- (void)drawRect:(NSRect)rect {
  for (size_t i = 0; i < kPatches.size(); ++i) {
    const Patch& p = kPatches[i];
    NSColor* color = p.p3 ? [NSColor colorWithDisplayP3Red:p.r green:p.g blue:p.b alpha:1]
                          : [NSColor colorWithSRGBRed:p.r green:p.g blue:p.b alpha:1];
    [color setFill];
    NSRectFill(NSMakeRect(i * kPatchPoints, 0, kPatchPoints, kPatchPoints));
  }
}
@end

int main(int argc, char** argv) {
  const std::string space = argc > 1 ? std::string(argv[1]).substr(6) : "709";  // "space=..."
  return spike::RunApp(
      [] {
        g_window = spike::ShowWindow(
            NSMakeRect(300, 300, kPatchPoints * kPatches.size(), kPatchPoints),
            [[PatchView alloc] init]);
      },
      [&]() -> int {
        usleep(800000);
        NSError* error = nil;
        SCShareableContent* content = spike::GetShareableContent(&error);
        SCWindow* window =
            content ? spike::FindWindow(content, (CGWindowID)g_window.windowNumber) : nil;
        if (!window) {
          printf("no window: %s\n", error.localizedDescription.UTF8String);
          return 2;
        }
        SCContentFilter* filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
        SCShareableContentInfo* info = [SCShareableContent infoForFilter:filter];
        const int width = static_cast<int>(info.contentRect.size.width * info.pointPixelScale) & ~1;
        const int height =
            static_cast<int>(info.contentRect.size.height * info.pointPixelScale) & ~1;
        SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
        config.width = width;
        config.height = height;
        config.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
        config.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_709_2;
        if (CFStringRef name = ColorSpace(space)) config.colorSpaceName = name;
        config.minimumFrameInterval = CMTimeMake(1, 30);
        config.ignoreShadowsSingleWindow = YES;
        config.showsCursor = NO;
        printf("color space %s, window %dx%d pixels, display %s\n", space.c_str(), width, height,
               [NSScreen mainScreen].colorSpace.localizedName.UTF8String);

        SpikeCapture* capture = [[SpikeCapture alloc] init];
        if (NSError* e = [capture startWithFilter:filter configuration:config]) {
          printf("start failed: %s\n", e.localizedDescription.UTF8String);
          return 2;
        }
        if (![capture waitForFrame:3]) {
          printf("no frame\n");
          return 2;
        }
        usleep(300000);
        CVPixelBufferRef frame = [capture copyLatest];
        [capture stop];
        const double captured = Compare("captured", frame);

        double worst = captured;
        for (bool hardware : {false, true}) {
          SpikeEncoder encoder;
          NSString* path = hardware ? @"/tmp/color_hw.mp4" : @"/tmp/color_sw.mp4";
          if (!encoder.Open(path, width, height, 30, 8'000'000, hardware)) return 2;
          for (int i = 0; i < 30; ++i) encoder.Encode(frame, i);
          if (!encoder.Finish()) return 2;
          CVPixelBufferRef decoded = DecodeLastFrame(path);
          if (!decoded) {
            printf("decoding %s failed\n", path.UTF8String);
            return 2;
          }
          worst = std::max(worst, Compare(encoder.encoder.c_str(), decoded));
          CVPixelBufferRelease(decoded);
        }
        CVPixelBufferRelease(frame);
        printf("RESULT space=%s largest error %.1f (limit 2)\n", space.c_str(), worst);
        return 0;
      });
}
