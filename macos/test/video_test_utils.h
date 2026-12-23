#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_VIDEO_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_VIDEO_TEST_UTILS_H_

#import <AVFoundation/AVFoundation.h>

#include <algorithm>
#include <string>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

// What an MP4 file holds, read back with AVFoundation.
struct VideoFileInfo {
  bool readable = false;
  double duration = 0;  // Seconds, of the video track.
  int width = 0;
  int height = 0;
  std::string codec;  // "avc1" for H.264.
  int frames = 0;
  std::string matrix;  // The YCbCr matrix tag.
  // Average Y, Cb, Cr of the first decoded frame, 8-bit studio range.
  double y = 0, cb = 0, cr = 0;
  // Average Y of the darkest and the brightest frame.
  double y_min = 0, y_max = 0;
  // Of the compressed track.
  double bitrate = 0;               // Bits per second.
  std::vector<double> key_frames;   // Presentation times, seconds.
  int64_t bytes = 0;
};

inline std::string FourCc(FourCharCode code) {
  return {static_cast<char>(code >> 24), static_cast<char>(code >> 16),
          static_cast<char>(code >> 8), static_cast<char>(code)};
}

inline VideoFileInfo ReadVideoFile(const std::string& path) {
  VideoFileInfo info;
  @autoreleasepool {
    AVURLAsset* asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:@(path.c_str())]
                                            options:nil];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    AVAssetTrack* track = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
#pragma clang diagnostic pop
    if (!track) return info;
    info.readable = true;
    info.duration = CMTimeGetSeconds(track.timeRange.duration);
    info.width = static_cast<int>(track.naturalSize.width);
    info.height = static_cast<int>(track.naturalSize.height);
    CMFormatDescriptionRef format =
        (__bridge CMFormatDescriptionRef)track.formatDescriptions.firstObject;
    if (format) {
      info.codec = FourCc(CMFormatDescriptionGetMediaSubType(format));
      CFTypeRef matrix = CMFormatDescriptionGetExtension(format, kCMFormatDescriptionExtension_YCbCrMatrix);
      if (matrix) info.matrix = [(__bridge NSString*)matrix UTF8String];
    }
    NSError* error = nil;
    AVAssetReader* reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
    AVAssetReaderTrackOutput* output = [AVAssetReaderTrackOutput
        assetReaderTrackOutputWithTrack:track
                         outputSettings:@{
                           (id)kCVPixelBufferPixelFormatTypeKey :
                               @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
                         }];
    [reader addOutput:output];
    [reader startReading];
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer]) {
      CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sample);
      if (pixels && info.frames == 0) {
        CVPixelBufferLockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
        const size_t w = CVPixelBufferGetWidthOfPlane(pixels, 1);
        const size_t h = CVPixelBufferGetHeightOfPlane(pixels, 1);
        double sum_y = 0, sum_cb = 0, sum_cr = 0;
        for (size_t row = 0; row < h; ++row) {
          const auto* uv = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 1)) +
                           row * CVPixelBufferGetBytesPerRowOfPlane(pixels, 1);
          const auto* luma = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 0)) +
                             2 * row * CVPixelBufferGetBytesPerRowOfPlane(pixels, 0);
          for (size_t x = 0; x < w; ++x) {
            sum_cb += uv[2 * x];
            sum_cr += uv[2 * x + 1];
            sum_y += luma[2 * x];
          }
        }
        info.y = sum_y / (w * h);
        info.cb = sum_cb / (w * h);
        info.cr = sum_cr / (w * h);
        CVPixelBufferUnlockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
      }
      if (pixels) {
        CVPixelBufferLockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
        const size_t w = CVPixelBufferGetWidthOfPlane(pixels, 0);
        const size_t h = CVPixelBufferGetHeightOfPlane(pixels, 0);
        double sum = 0;
        for (size_t row = 0; row < h; ++row) {
          const auto* luma = static_cast<const uint8_t*>(CVPixelBufferGetBaseAddressOfPlane(pixels, 0)) +
                             row * CVPixelBufferGetBytesPerRowOfPlane(pixels, 0);
          for (size_t x = 0; x < w; ++x) sum += luma[x];
        }
        CVPixelBufferUnlockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
        const double average = sum / (w * h);
        info.y_min = info.frames == 0 ? average : std::min(info.y_min, average);
        info.y_max = info.frames == 0 ? average : std::max(info.y_max, average);
        ++info.frames;
      }
      CFRelease(sample);
    }

    // The compressed samples: sizes and sync samples.
    AVAssetReader* raw_reader = [AVAssetReader assetReaderWithAsset:asset error:&error];
    AVAssetReaderTrackOutput* raw = [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track
                                                                               outputSettings:nil];
    [raw_reader addOutput:raw];
    [raw_reader startReading];
    while (CMSampleBufferRef sample = [raw copyNextSampleBuffer]) {
      info.bytes += static_cast<int64_t>(CMSampleBufferGetTotalSampleSize(sample));
      CFArrayRef attachments = CMSampleBufferGetSampleAttachmentsArray(sample, false);
      const bool not_sync =
          attachments && CFArrayGetCount(attachments) > 0 &&
          CFDictionaryGetValue(
              static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(attachments, 0)),
              kCMSampleAttachmentKey_NotSync) == kCFBooleanTrue;
      if (!not_sync && CMSampleBufferGetNumSamples(sample) > 0) {
        info.key_frames.push_back(CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample)));
      }
      CFRelease(sample);
    }
    if (info.duration > 0) info.bitrate = info.bytes * 8 / info.duration;
  }
  return info;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_VIDEO_TEST_UTILS_H_
