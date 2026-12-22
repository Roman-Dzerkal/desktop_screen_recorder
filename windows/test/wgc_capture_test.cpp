#include <gtest/gtest.h>

#include <winrt/Windows.Foundation.Metadata.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "src/capture_access.h"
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
      [&](const RecorderError&) { ++errors; }, nullptr);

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
  capture->Start([](const CapturedFrame&) {}, [](const RecorderError&) {}, nullptr);
  capture->Stop();
  capture->Stop();
}

TEST_F(WgcCaptureTest, RepeatedSessionsDoNotFail) {
  auto device = CreateD3D11Device();
  for (int i = 0; i < 20; ++i) {
    auto capture = WgcCapture::ForPrimaryMonitor(device);
    std::atomic<int> frames{0};
    capture->Start([&](const CapturedFrame&) { ++frames; },
                   [](const RecorderError&) {}, nullptr);
    std::this_thread::sleep_for(50ms);
    capture->Stop();
  }
}

TEST_F(WgcCaptureTest, EveryOptionCombinationCaptures) {
  auto device = CreateD3D11Device();
  auto item = WgcCapture::CreateItemForMonitor(WgcCapture::PrimaryMonitor());
  for (const bool cursor : {true, false}) {
    for (const bool border : {true, false}) {
      SCOPED_TRACE(testing::Message() << "cursor=" << cursor << " border=" << border);
      auto capture = WgcCapture::ForItem(device, item, CaptureOptions{cursor, border});
      std::atomic<int> frames{0};
      std::atomic<int> errors{0};
      capture->Start([&](const CapturedFrame&) { ++frames; },
                     [&](const RecorderError&) { ++errors; }, nullptr);
      std::this_thread::sleep_for(300ms);
      capture->Stop();
      EXPECT_GT(frames, 0);
      EXPECT_EQ(errors, 0);
    }
  }
}

TEST_F(WgcCaptureTest, BorderlessCaptureIsAllowedOnWindows11) {
  using winrt::Windows::Foundation::Metadata::ApiInformation;
  if (!ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession",
                                         L"IsBorderRequired")) {
    GTEST_SKIP() << "This Windows version always draws the capture border.";
  }
  EXPECT_TRUE(IsBorderlessCaptureAllowed());
  EXPECT_TRUE(IsBorderlessCaptureAllowed()) << "The cached answer must not change";
}

namespace {

// Captures one frame of the primary monitor and returns the BGRA pixels of
// the |size| x |size| square centered at |center| (monitor coordinates).
std::vector<uint8_t> CaptureSquare(bool show_cursor, POINT center, int size) {
  auto device = CreateD3D11Device();
  auto capture = WgcCapture::ForItem(
      device, WgcCapture::CreateItemForMonitor(WgcCapture::PrimaryMonitor()),
      CaptureOptions{show_cursor, true});

  D3D11_TEXTURE2D_DESC desc = {};
  desc.Width = desc.Height = size;
  desc.MipLevels = desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  winrt::com_ptr<ID3D11Texture2D> staging;
  winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));

  std::mutex mutex;
  std::condition_variable copied;
  bool done = false;
  capture->Start(
      [&](const CapturedFrame& frame) {
        std::lock_guard lock(mutex);
        if (done) return;
        winrt::com_ptr<ID3D11DeviceContext> context;
        device->GetImmediateContext(context.put());
        const D3D11_BOX box = {static_cast<UINT>(center.x - size / 2),
                               static_cast<UINT>(center.y - size / 2), 0,
                               static_cast<UINT>(center.x + size / 2),
                               static_cast<UINT>(center.y + size / 2), 1};
        context->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, frame.texture, 0, &box);
        done = true;
        copied.notify_all();
      },
      [](const RecorderError&) {}, nullptr);
  {
    std::unique_lock lock(mutex);
    copied.wait_for(lock, 2s, [&] { return done; });
  }
  capture->Stop();
  if (!done) return {};

  winrt::com_ptr<ID3D11DeviceContext> context;
  device->GetImmediateContext(context.put());
  D3D11_MAPPED_SUBRESOURCE mapped = {};
  winrt::check_hresult(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
  std::vector<uint8_t> pixels;
  for (int row = 0; row < size; ++row) {
    const auto* begin = static_cast<const uint8_t*>(mapped.pData) + row * mapped.RowPitch;
    pixels.insert(pixels.end(), begin, begin + size * 4);
  }
  context->Unmap(staging.get(), 0);
  return pixels;
}

}  // namespace

// Moves the mouse to the middle of the primary monitor for a moment. Skips
// instead of failing when the desktop is in use (mouse moved, screen
// animating).
TEST_F(WgcCaptureTest, ShowCursorControlsWhetherTheCursorIsDrawn) {
  constexpr int kCursorSquare = 64;
  // Physical pixels, matching the captured frames.
  const DPI_AWARENESS_CONTEXT saved_awareness =
      SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  MONITORINFO info = {sizeof(info)};
  GetMonitorInfoW(WgcCapture::PrimaryMonitor(), &info);
  const POINT center = {(info.rcMonitor.right - info.rcMonitor.left) / 2,
                        (info.rcMonitor.bottom - info.rcMonitor.top) / 2};
  const POINT target = {info.rcMonitor.left + center.x, info.rcMonitor.top + center.y};
  POINT saved = {};
  GetCursorPos(&saved);

  // Puts the cursor in the middle before each capture and notes whether
  // anyone moved the mouse away while the frame was taken.
  bool cursor_moved = false;
  auto capture_at_center = [&](bool show_cursor) {
    SetCursorPos(target.x, target.y);
    std::this_thread::sleep_for(100ms);
    auto pixels = CaptureSquare(show_cursor, center, kCursorSquare);
    POINT now = {};
    GetCursorPos(&now);
    if (now.x != target.x || now.y != target.y) cursor_moved = true;
    return pixels;
  };

  const auto without_a = capture_at_center(false);
  const auto without_b = capture_at_center(false);
  const auto with = capture_at_center(true);
  CURSORINFO cursor = {sizeof(cursor)};
  const bool visible = GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING);
  SetCursorPos(saved.x, saved.y);
  if (saved_awareness) SetThreadDpiAwarenessContext(saved_awareness);

  if (!visible) GTEST_SKIP() << "The mouse cursor is hidden.";
  if (cursor_moved) GTEST_SKIP() << "The mouse was moved during the test.";
  ASSERT_FALSE(without_a.empty());
  ASSERT_FALSE(with.empty());
  if (without_a != without_b) GTEST_SKIP() << "The screen under the cursor keeps changing.";
  EXPECT_NE(with, without_a) << "The cursor was not drawn with show_cursor = true";
}

}  // namespace test
}  // namespace desktop_screen_recorder
