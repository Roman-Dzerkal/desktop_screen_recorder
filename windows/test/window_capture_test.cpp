// Records real windows created by the test. Needs an interactive desktop
// session.

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>
#include <vector>

#include "src/d3d11_device.h"
#include "src/recorder_controller.h"
#include "src/session_factory.h"
#include "src/wgc_capture.h"
#include "src/win32_monitor_provider.h"
#include "src/win32_window_provider.h"
#include "test/fake_recording_session.h"
#include "test/test_utils.h"
#include "test/test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr COLORREF kRed = RGB(255, 0, 0);
constexpr double kHnsPerSecond = 10'000'000.0;

class WindowCaptureTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) GTEST_SKIP() << "WGC is not supported here.";
  }

  WgcSessionFactory factory_{std::make_shared<const Win32MonitorProvider>()};
};

// Reads the BGRA pixel at the center of |frame|'s content.
uint32_t CenterPixel(ID3D11Device* device, const CapturedFrame& frame) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = 1;
  desc.Height = 1;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  winrt::com_ptr<ID3D11Texture2D> staging;
  winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));
  winrt::com_ptr<ID3D11DeviceContext> context;
  device->GetImmediateContext(context.put());
  const D3D11_BOX box{frame.width / 2, frame.height / 2, 0, frame.width / 2 + 1,
                      frame.height / 2 + 1, 1};
  context->CopySubresourceRegion(staging.get(), 0, 0, 0, 0, frame.texture, 0, &box);
  D3D11_MAPPED_SUBRESOURCE mapped{};
  winrt::check_hresult(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
  const uint32_t pixel = *static_cast<const uint32_t*>(mapped.pData);
  context->Unmap(staging.get(), 0);
  return pixel;
}

}  // namespace

TEST(Win32WindowProviderTest, ListsVisibleWindowsButNotToolWindows) {
  TestWindow app(L"dsr test app window", 400, 300, kRed);
  TestWindow tool(L"dsr test tool window", 200, 150, kRed, WS_EX_TOOLWINDOW);

  const std::vector<WindowInfo> windows = Win32WindowProvider().List();
  const WindowInfo* found = nullptr;
  for (const WindowInfo& window : windows) {
    EXPECT_NE(window.handle, tool.handle()) << "Tool windows are not listed";
    if (window.handle == app.handle()) found = &window;
  }
  ASSERT_NE(found, nullptr);
  EXPECT_EQ(found->title, L"dsr test app window");
  EXPECT_EQ(found->process_name, L"desktop_screen_recorder_test.exe");
  EXPECT_GT(found->width, 100u);
  EXPECT_GT(found->height, 100u);
  EXPECT_FALSE(found->is_minimized);

  EXPECT_EQ(WindowHandle(WindowId(app.handle())), app.handle());
}

TEST_F(WindowCaptureTest, CapturesTheWindowContent) {
  TestWindow window(L"dsr capture content", 400, 300, kRed);
  auto device = CreateD3D11Device();
  auto capture =
      WgcCapture::ForItem(device, WgcCapture::CreateItemForWindow(window.handle()));
  EXPECT_GT(capture->width(), 100u);

  std::mutex mutex;
  std::condition_variable got_frame;
  std::optional<uint32_t> pixel;
  capture->Start(
      [&](const CapturedFrame& frame) {
        std::lock_guard lock(mutex);
        if (pixel) return;
        pixel = CenterPixel(device.get(), frame);
        got_frame.notify_all();
      },
      nullptr, nullptr);
  {
    std::unique_lock lock(mutex);
    got_frame.wait_for(lock, 2s, [&] { return pixel.has_value(); });
  }
  capture->Stop();
  ASSERT_TRUE(pixel.has_value());
  EXPECT_EQ(*pixel & 0x00FFFFFF, 0x00FF0000u) << std::hex << *pixel << " is not red";
}

TEST_F(WindowCaptureTest, FramesFollowTheWindowSize) {
  TestWindow window(L"dsr capture resize", 400, 300, kRed);
  auto device = CreateD3D11Device();
  auto capture =
      WgcCapture::ForItem(device, WgcCapture::CreateItemForWindow(window.handle()));
  const uint32_t initial_width = capture->width();

  std::mutex mutex;
  uint32_t last_width = 0;
  uint32_t last_texture_width = 0;
  capture->Start(
      [&](const CapturedFrame& frame) {
        D3D11_TEXTURE2D_DESC desc{};
        frame.texture->GetDesc(&desc);
        std::lock_guard lock(mutex);
        last_width = frame.width;
        last_texture_width = desc.Width;
      },
      nullptr, nullptr);
  std::this_thread::sleep_for(200ms);
  window.Resize(700, 500);
  // Frames arrive when the window changes; make sure it repaints.
  for (int i = 0; i < 10; ++i) {
    InvalidateRect(window.handle(), nullptr, TRUE);
    std::this_thread::sleep_for(50ms);
  }
  capture->Stop();

  std::lock_guard lock(mutex);
  EXPECT_GT(last_width, initial_width) << "The content size follows the window";
  EXPECT_EQ(last_texture_width, last_width) << "The frame pool was recreated at the new size";
}

TEST_F(WindowCaptureTest, ClosingTheWindowCallsOnClosedOnce) {
  auto window = std::make_unique<TestWindow>(L"dsr capture close", 400, 300, kRed);
  auto device = CreateD3D11Device();
  auto capture = WgcCapture::ForItem(device, WgcCapture::CreateItemForWindow(window->handle()),
                                     {}, window->handle());
  std::atomic<int> closed{0};
  std::atomic<int> errors{0};
  capture->Start([](const CapturedFrame&) {}, [&](const RecorderError&) { ++errors; },
                 [&] { ++closed; });
  std::this_thread::sleep_for(200ms);
  window.reset();
  EXPECT_TRUE(WaitUntil([&] { return closed == 1; }));
  std::this_thread::sleep_for(100ms);
  capture->Stop();
  EXPECT_EQ(closed, 1);
  EXPECT_EQ(errors, 0);
}

TEST_F(WindowCaptureTest, UnknownWindowIsWindowNotFound) {
  for (HWND window : {static_cast<HWND>(nullptr), reinterpret_cast<HWND>(0x7FFF0001)}) {
    try {
      factory_.Create({L"unused.mp4", 30, WindowTarget{window}});
      ADD_FAILURE() << "Create() should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kWindowNotFound);
    }
  }
}

TEST_F(WindowCaptureTest, RecordsAWindowAndKeepsTheVideoSizeWhenResized) {
  TestWindow window(L"dsr record resize", 500, 400, kRed);
  TempFile file(L"window.mp4");
  const RecordingOptions options{file.path(), 30, WindowTarget{window.handle()}};
  auto session = factory_.Create(options);
  int errors = 0;
  session->Start(options, [&](const RecorderError&) { ++errors; }, nullptr);
  std::this_thread::sleep_for(300ms);
  window.Resize(800, 300);  // Wider: fitted with bars above and below.
  std::this_thread::sleep_for(300ms);
  window.Resize(300, 600);  // Taller than the texture is wide: bars left and right.
  std::this_thread::sleep_for(300ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_EQ(errors, 0);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.width, summary.width);
  EXPECT_EQ(info.height, summary.height);
  EXPECT_GT(summary.width, 300u);
  EXPECT_NEAR(info.duration_hns / kHnsPerSecond, 0.9, 0.25);
  EXPECT_GE(info.frames, 20);
}

TEST_F(WindowCaptureTest, ClosingTheWindowFinishesTheRecordingWithTheFileKept) {
  auto window = std::make_unique<TestWindow>(L"dsr record close", 500, 400, kRed);
  TempFile file(L"window_closed.mp4");

  std::mutex mutex;
  std::vector<RecordingResult> finished;
  std::vector<RecorderError> async_errors;
  RecorderController controller(
      [this](const RecordingOptions& options) { return factory_.Create(options); },
      [&](RecordingState, const RecorderError* error) {
        std::lock_guard lock(mutex);
        if (error) async_errors.push_back(*error);
      },
      [&](const RecordingResult& result) {
        std::lock_guard lock(mutex);
        finished.push_back(result);
      });

  std::promise<std::optional<RecorderError>> started;
  controller.Start({file.path(), 30, WindowTarget{window->handle()}},
                   [&](std::optional<RecorderError> error) { started.set_value(error); });
  ASSERT_FALSE(started.get_future().get().has_value());
  std::this_thread::sleep_for(500ms);
  window.reset();  // The user closes the window.

  ASSERT_TRUE(WaitUntil([&] { return controller.state() == RecordingState::kIdle; }));
  {
    std::lock_guard lock(mutex);
    EXPECT_TRUE(async_errors.empty());
    ASSERT_EQ(finished.size(), 1u);
    EXPECT_EQ(finished[0].end_reason, EndReason::kSourceClosed);
    EXPECT_NEAR(finished[0].duration_hns / kHnsPerSecond, 0.5, 0.25);
  }
  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info)) << "The file must be finalized and playable";
  EXPECT_GE(info.frames, 8);
}

}  // namespace test
}  // namespace desktop_screen_recorder
