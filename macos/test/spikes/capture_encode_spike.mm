// Experiment: how much CPU and memory does ScreenCaptureKit -> VideoToolbox
// -> AVAssetWriter cost at a constant frame rate, with the software and the
// hardware H.264 encoder? Are frame times on the host clock, and is that the
// clock of std::chrono::steady_clock?
//
//   capture_encode_spike [fps=60] [seconds=15] [encoder=sw|hw|none]
//                        [height=0 (original)] [source=display|window|region]
//                        [format=420v|bgra] [out=/tmp/spike.mp4]
//
// A window with a moving bar keeps the picture changing.
#import <AppKit/AppKit.h>
#import <CoreMedia/CoreMedia.h>

#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

#include "spike_capture.h"
#include "spike_encoder.h"
#include "spike_utils.h"

@interface MovingBarView : NSView
@end

@implementation MovingBarView
- (void)drawRect:(NSRect)rect {
  [[NSColor blackColor] setFill];
  NSRectFill(self.bounds);
  const CGFloat width = self.bounds.size.width;
  const CGFloat x = std::fmod(spike::HostNow() * width / 2, width);
  [[NSColor whiteColor] setFill];
  NSRectFill(NSMakeRect(x, 0, 40, self.bounds.size.height));
}
@end

namespace {

std::map<std::string, std::string> ParseArgs(int argc, char** argv) {
  std::map<std::string, std::string> args;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    const auto eq = arg.find('=');
    if (eq != std::string::npos) args[arg.substr(0, eq)] = arg.substr(eq + 1);
  }
  return args;
}

std::string Get(const std::map<std::string, std::string>& args, const char* key,
                const char* fallback) {
  const auto it = args.find(key);
  return it == args.end() ? fallback : it->second;
}

NSWindow* g_window;

}  // namespace

int main(int argc, char** argv) {
  const auto args = ParseArgs(argc, argv);
  const int fps = std::stoi(Get(args, "fps", "60"));
  const double seconds = std::stod(Get(args, "seconds", "15"));
  const std::string encoder_kind = Get(args, "encoder", "sw");
  const int target_height = std::stoi(Get(args, "height", "0"));
  const std::string source = Get(args, "source", "display");
  const std::string format = Get(args, "format", "420v");
  const std::string out = Get(args, "out", "/tmp/spike.mp4");

  return spike::RunApp(
      [] {
        MovingBarView* view = [[MovingBarView alloc] init];
        g_window = spike::ShowWindow(NSMakeRect(200, 200, 800, 450), view);
        [NSTimer scheduledTimerWithTimeInterval:1.0 / 120
                                        repeats:YES
                                          block:^(NSTimer*) {
                                            view.needsDisplay = YES;
                                          }];
      },
      [&]() -> int {
        printf("host clock minus steady_clock: %.6f s\n", spike::HostNow() - spike::SteadyNow());
        printf("screen capture access (preflight): %d\n", CGPreflightScreenCaptureAccess());
        usleep(500000);  // Let the window appear.
        NSError* error = nil;
        SCShareableContent* content = spike::GetShareableContent(&error);
        if (!content) {
          printf("no shareable content: %s (code %ld)\n", error.localizedDescription.UTF8String,
                 static_cast<long>(error.code));
          return 2;
        }
        SCDisplay* display = spike::MainDisplay(content);
        SCContentFilter* filter;
        if (source == "window") {
          SCWindow* window = spike::FindWindow(content, (CGWindowID)g_window.windowNumber);
          if (!window) {
            printf("own window not found\n");
            return 2;
          }
          filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:window];
        } else {
          filter = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
        }
        SCShareableContentInfo* info = [SCShareableContent infoForFilter:filter];
        const double scale = info.pointPixelScale;
        CGRect source_rect = info.contentRect;  // Points.
        if (source == "region") {
          source_rect = CGRectMake(100, 100, 640, 360);
        }
        int width = static_cast<int>(source_rect.size.width * scale) & ~1;
        int height = static_cast<int>(source_rect.size.height * scale) & ~1;
        if (target_height > 0 && height > target_height) {
          width = static_cast<int>(std::lround(double(width) * target_height / height)) & ~1;
          height = target_height & ~1;
        }
        printf("display %u: %ldx%ld points, scale %.2f, content %s -> video %dx%d at %d fps\n",
               display.displayID, static_cast<long>(display.width),
               static_cast<long>(display.height), scale,
               NSStringFromRect(NSRectFromCGRect(info.contentRect)).UTF8String, width, height, fps);

        SCStreamConfiguration* config = [[SCStreamConfiguration alloc] init];
        config.width = width;
        config.height = height;
        if (source == "region") config.sourceRect = source_rect;
        config.minimumFrameInterval = CMTimeMake(1, fps);
        config.queueDepth = 5;
        config.showsCursor = YES;
        config.scalesToFit = YES;
        config.preservesAspectRatio = YES;
        config.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
        config.captureResolution = SCCaptureResolutionBest;
        config.ignoreShadowsSingleWindow = YES;
        if (format == "bgra") {
          config.pixelFormat = kCVPixelFormatType_32BGRA;
        } else {
          config.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
          config.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_709_2;
          config.colorSpaceName = kCGColorSpaceSRGB;
        }

        SpikeCapture* capture = [[SpikeCapture alloc] init];
        if (NSError* e = [capture startWithFilter:filter configuration:config]) {
          printf("start failed: %s (code %ld)\n", e.localizedDescription.UTF8String,
                 static_cast<long>(e.code));
          return 2;
        }
        if (![capture waitForFrame:3]) {
          printf("no frame within 3 s\n");
          return 2;
        }

        SpikeEncoder encoder;
        const bool encode = encoder_kind != "none";
        // Medium quality of bitrate_policy: 0.15 bits per pixel, 2..40 Mbit/s.
        const int bitrate = std::clamp(static_cast<int>(0.15 * width * height * fps),
                                       2'000'000, 40'000'000);
        if (encode && !encoder.Open(@(out.c_str()), width, height, fps, bitrate,
                                    encoder_kind == "hw")) {
          return 2;
        }
        if (encode) {
          printf("encoder: %s, hardware %d, %.1f Mbit/s\n", encoder.encoder.c_str(),
                 encoder.is_hardware, bitrate / 1e6);
        }

        const double cpu_start = spike::CpuSeconds();
        const double encoder_cpu_start = spike::ProcessCpuSeconds("VTEncoderXPCService");
        const double replayd_cpu_start = spike::ProcessCpuSeconds("replayd");
        const double start = spike::HostNow();
        double max_memory = 0, memory_sum = 0;
        int memory_samples = 0;
        double next_sample = start + 1;
        long written = 0, skipped = 0;
        for (int64_t index = 0;; ++index) {
          const double due = start + double(index) / fps;
          if (due - start >= seconds) break;
          double now = spike::HostNow();
          if (now < due) {
            usleep(static_cast<useconds_t>((due - now) * 1e6));
          } else if (now - due > 1.0 / fps && index > 0) {
            ++skipped;  // Behind: leave this frame out.
            continue;
          }
          CVPixelBufferRef frame = [capture copyLatest];
          if (encode) encoder.Encode(frame, index);
          CVPixelBufferRelease(frame);
          ++written;
          now = spike::HostNow();
          if (now >= next_sample) {
            const double mb = spike::PhysFootprintMb();
            max_memory = std::max(max_memory, mb);
            memory_sum += mb;
            ++memory_samples;
            next_sample += 1;
          }
        }
        const double wall = spike::HostNow() - start;
        const double cpu = spike::CpuSeconds() - cpu_start;
        const double encoder_cpu =
            spike::ProcessCpuSeconds("VTEncoderXPCService") - encoder_cpu_start;
        const double replayd_cpu = spike::ProcessCpuSeconds("replayd") - replayd_cpu_start;
        [capture stop];
        const bool finished = encode ? encoder.Finish() : true;

        printf("written %ld frames, skipped %ld in %.2f s\n", written, skipped, wall);
        [capture printReport];
        if (encode) {
          NSDictionary* attributes =
              [[NSFileManager defaultManager] attributesOfItemAtPath:@(out.c_str()) error:nil];
          printf("encoded %ld, dropped by writer %ld, errors %ld, finished %d, file %.1f MB\n",
                 encoder.encoded, encoder.dropped, encoder.errors, finished,
                 [attributes fileSize] / 1048576.0);
        }
        printf("CPU of one core: process %.1f %%, VTEncoderXPCService %.1f %%, together %.1f %%; "
               "replayd %.1f %%\n",
               cpu / wall * 100, encoder_cpu / wall * 100, (cpu + encoder_cpu) / wall * 100,
               replayd_cpu / wall * 100);
        printf("CPU %.1f %% of one core; phys_footprint avg %.1f MB, max %.1f MB\n",
               cpu / wall * 100, memory_samples ? memory_sum / memory_samples : 0, max_memory);
        return finished ? 0 : 1;
      });
}
