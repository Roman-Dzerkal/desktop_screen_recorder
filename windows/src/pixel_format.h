#ifndef DESKTOP_SCREEN_RECORDER_PIXEL_FORMAT_H_
#define DESKTOP_SCREEN_RECORDER_PIXEL_FORMAT_H_

namespace desktop_screen_recorder {

// Pixel format of video frames on the GPU.
// kBgra: DXGI_FORMAT_B8G8R8A8_UNORM, full-range RGB.
// kNv12: DXGI_FORMAT_NV12, 8-bit 4:2:0 YCbCr, BT.709 studio range (Y 16..235),
// what H.264 encoders take. Its width and height are even.
enum class PixelFormat { kBgra, kNv12 };

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_PIXEL_FORMAT_H_
