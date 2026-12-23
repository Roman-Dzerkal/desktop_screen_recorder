#include "cg_image.h"

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

constexpr CGBitmapInfo kBgraOpaque =
    static_cast<CGBitmapInfo>(kCGImageAlphaNoneSkipFirst) | kCGBitmapByteOrder32Little;

CfPtr<CGColorSpaceRef> Srgb() {
  return CfPtr<CGColorSpaceRef>::Adopt(CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
}

}  // namespace

CfPtr<CGImageRef> MakeCgImage(const BgraImage& image) {
  CFDataRef data = CFDataCreate(nullptr, image.pixels.data(),
                                static_cast<CFIndex>(image.pixels.size()));
  const auto provider =
      CfPtr<CGDataProviderRef>::Adopt(data ? CGDataProviderCreateWithCFData(data) : nullptr);
  if (data) CFRelease(data);
  CGImageRef result =
      provider ? CGImageCreate(image.width, image.height, 8, 32, image.stride(), Srgb().get(),
                               kBgraOpaque, provider.get(), nullptr, false,
                               kCGRenderingIntentDefault)
               : nullptr;
  if (!result) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable, "Failed to create the image.");
  }
  return CfPtr<CGImageRef>::Adopt(result);
}

BgraImage ToBgraImage(CGImageRef image, uint32_t width, uint32_t height) {
  BgraImage result{width, height, std::vector<uint8_t>(size_t{width} * height * 4)};
  const auto context = CfPtr<CGContextRef>::Adopt(
      CGBitmapContextCreate(result.pixels.data(), width, height, 8, result.stride(), Srgb().get(),
                            kBgraOpaque));
  if (!context) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "Failed to read the captured image.");
  }
  CGContextSetInterpolationQuality(context.get(), kCGInterpolationHigh);
  CGContextDrawImage(context.get(), CGRectMake(0, 0, width, height), image);
  // Opaque: the skipped byte is undefined.
  for (size_t i = 3; i < result.pixels.size(); i += 4) result.pixels[i] = 255;
  return result;
}

}  // namespace desktop_screen_recorder
