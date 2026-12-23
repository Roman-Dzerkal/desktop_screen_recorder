#include "image_io_encoder.h"

#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <algorithm>

#include "cg_image.h"

namespace desktop_screen_recorder {

namespace {

std::vector<uint8_t> Encode(const BgraImage& image, UTType* type, NSDictionary* properties) {
  @autoreleasepool {
    const CfPtr<CGImageRef> cg_image = MakeCgImage(image);
    NSMutableData* data = [NSMutableData data];
    const auto destination = CfPtr<CGImageDestinationRef>::Adopt(CGImageDestinationCreateWithData(
        (__bridge CFMutableDataRef)data, (__bridge CFStringRef)type.identifier, 1, nullptr));
    if (!destination) {
      throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                   "ImageIO cannot write this image format.");
    }
    CGImageDestinationAddImage(destination.get(), cg_image.get(),
                               (__bridge CFDictionaryRef)properties);
    if (!CGImageDestinationFinalize(destination.get())) {
      throw RecorderErrorException(ErrorCode::kEncoderUnavailable, "Failed to encode the image.");
    }
    const auto* bytes = static_cast<const uint8_t*>(data.bytes);
    return {bytes, bytes + data.length};
  }
}

}  // namespace

std::vector<uint8_t> PngImageEncoder::Encode(const BgraImage& image, uint32_t) const {
  return desktop_screen_recorder::Encode(image, UTTypePNG, @{});
}

std::vector<uint8_t> JpegImageEncoder::Encode(const BgraImage& image, uint32_t quality) const {
  const double q = std::clamp(quality, 1u, 100u) / 100.0;
  return desktop_screen_recorder::Encode(
      image, UTTypeJPEG, @{(__bridge NSString*)kCGImageDestinationLossyCompressionQuality : @(q)});
}

}  // namespace desktop_screen_recorder
