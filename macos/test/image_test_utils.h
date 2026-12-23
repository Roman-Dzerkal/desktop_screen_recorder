// Reads images back for the screenshot tests.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_IMAGE_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_IMAGE_TEST_UTILS_H_

#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "src/bgra_image.h"
#include "src/cg_image.h"

namespace desktop_screen_recorder {
namespace test {

struct Rgb {
  int r, g, b;
};

inline bool Near(Rgb a, Rgb b, int tolerance) {
  return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance &&
         std::abs(a.b - b.b) <= tolerance;
}

inline Rgb PixelOf(const BgraImage& image, uint32_t x, uint32_t y) {
  const uint8_t* pixel = image.pixels.data() + size_t{y} * image.stride() + size_t{x} * 4;
  return {pixel[2], pixel[1], pixel[0]};
}

inline std::vector<uint8_t> ReadBytes(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

inline bool StartsWith(const std::vector<uint8_t>& bytes, const std::vector<uint8_t>& start) {
  return bytes.size() >= start.size() && std::equal(start.begin(), start.end(), bytes.begin());
}
inline bool IsPng(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'});
}
inline bool IsJpeg(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {0xFF, 0xD8, 0xFF});
}
inline bool IsWebp(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, {'R', 'I', 'F', 'F'}) && bytes.size() > 12 && bytes[8] == 'W';
}

// Decodes PNG, JPEG or WebP with ImageIO into sRGB pixels; empty on failure.
inline BgraImage DecodeImage(const std::vector<uint8_t>& bytes) {
  @autoreleasepool {
    NSData* data = [NSData dataWithBytes:bytes.data() length:bytes.size()];
    const auto source = CfPtr<CGImageSourceRef>::Adopt(
        CGImageSourceCreateWithData((__bridge CFDataRef)data, nullptr));
    const auto image = CfPtr<CGImageRef>::Adopt(
        source ? CGImageSourceCreateImageAtIndex(source.get(), 0, nullptr) : nullptr);
    if (!image) return {};
    return ToBgraImage(image.get(), static_cast<uint32_t>(CGImageGetWidth(image.get())),
                       static_cast<uint32_t>(CGImageGetHeight(image.get())));
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_IMAGE_TEST_UTILS_H_
