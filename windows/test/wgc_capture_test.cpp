#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "src/d3d11_device.h"
#include "src/wgc_capture.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class WgcCaptureTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) {
      GTEST_SKIP() << "Windows Graphics Capture is not supported here.";
    }
  }
};

}  // namespace

TEST_F(WgcCaptureTest, CapturesFramesFromPrimaryMonitor) {
  auto capture = WgcCapture::ForPrimaryMonitor(CreateD3D11Device());
  ASSERT_GT(capture->width(), 0u);
  ASSERT_GT(capture->height(), 0u);

  std::atomic<int> frames{0};
  std::atomic<int> errors{0};
  std::atomic<bool> timestamps_monotonic{true};
  std::atomic<bool> sizes_match{true};
  int64_t last_timestamp = 0;  // Only touched inside the frame handler.

  capture->Start(
      [&](const CapturedFrame& frame) {
        if (frame.timestamp_hns <= last_timestamp) timestamps_monotonic = false;
        last_timestamp = frame.timestamp_hns;

        D3D11_TEXTURE2D_DESC desc{};
        frame.texture->GetDesc(&desc);
        if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM ||
            frame.width != capture->width() ||
            frame.height != capture->height()) {
          sizes_match = false;
        }
        ++frames;
      },
      [&](const RecorderError&) { ++errors; });

  // WGC delivers frames only when the screen changes, but always at least
  // the first one.
  std::this_thread::sleep_for(1s);
  capture->Stop();

  const int frames_at_stop = frames;
  std::this_thread::sleep_for(200ms);

  EXPECT_GT(frames_at_stop, 0);
  EXPECT_EQ(frames, frames_at_stop) << "Frames delivered after Stop()";
  EXPECT_EQ(errors, 0);
  EXPECT_TRUE(timestamps_monotonic);
  EXPECT_TRUE(sizes_match);
}

TEST_F(WgcCaptureTest, StopIsIdempotentAndSafeBeforeStart) {
  auto capture = WgcCapture::ForPrimaryMonitor(CreateD3D11Device());
  capture->Stop();
  capture->Start([](const CapturedFrame&) {}, [](const RecorderError&) {});
  capture->Stop();
  capture->Stop();
}

TEST_F(WgcCaptureTest, RepeatedSessionsDoNotFail) {
  auto device = CreateD3D11Device();
  for (int i = 0; i < 20; ++i) {
    auto capture = WgcCapture::ForPrimaryMonitor(device);
    std::atomic<int> frames{0};
    capture->Start([&](const CapturedFrame&) { ++frames; },
                   [](const RecorderError&) {});
    std::this_thread::sleep_for(50ms);
    capture->Stop();
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
