#include "stream_configuration.h"

#import <CoreMedia/CoreMedia.h>

#include <algorithm>

namespace desktop_screen_recorder {

VideoSize VideoSizeFor(VideoSize source, VideoResolution resolution) {
  const VideoSize fit = FitResolution(source.width, source.height, resolution);
  return {std::max<uint32_t>(fit.width & ~1u, 2), std::max<uint32_t>(fit.height & ~1u, 2)};
}

SCStreamConfiguration* MakeStreamConfiguration(VideoSize size, uint32_t fps, bool show_cursor) {
  SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
  configuration.width = size.width;
  configuration.height = size.height;
  configuration.minimumFrameInterval = CMTimeMake(1, static_cast<int32_t>(fps));
  configuration.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
  configuration.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_709_2;
  configuration.colorSpaceName = kCGColorSpaceSRGB;
  configuration.showsCursor = show_cursor;
  configuration.scalesToFit = YES;
  configuration.preservesAspectRatio = YES;
  configuration.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
  // The slot and the encoder hold a few frames of the stream's pool.
  configuration.queueDepth = 6;
  return configuration;
}

}  // namespace desktop_screen_recorder
