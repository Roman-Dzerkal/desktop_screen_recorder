#include <gtest/gtest.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "src/polled_capture.h"
#include "src/randr_monitor_provider.h"
#include "src/x11_session_factory.h"
#include "src/x11_window_provider.h"
#include "src/x11_window_source.h"
#include "test/capture_probe.h"
#include "test/temp_dir.h"
#include "test/x11_test_screen.h"
#include "test/x11_test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr Rgb kRed{220, 20, 30};
constexpr Rgb kGreen{10, 200, 60};
constexpr Rgb kBlue{20, 40, 210};

class X11WindowTest : public X11Test {
 protected:
  static PolledCapture Capture(PlatformWindow window, bool show_cursor = false) {
    return PolledCapture(std::make_unique<X11WindowSource>(window, show_cursor), 60);
  }

  static ErrorCode ErrorOf(PlatformWindow window) {
    try {
      X11WindowSource source(window, false);
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  }

  static std::optional<WindowInfo> Find(PlatformWindow window) {
    for (WindowInfo& info : X11WindowProvider().List()) {
      if (info.handle == window) return std::move(info);
    }
    return std::nullopt;
  }

  template <typename Condition>
  static bool WaitFor(Condition condition) {
    for (int i = 0; i < 500; ++i) {
      if (condition()) return true;
      std::this_thread::sleep_for(10ms);
    }
    return false;
  }
};

// Runs a real window manager.
class WindowManager {
 public:
  WindowManager() {
    char name[] = "openbox";
    char option[] = "--sm-disable";
    char* arguments[] = {name, option, nullptr};
    if (posix_spawnp(&process_, name, nullptr, nullptr, arguments, environ) != 0) process_ = 0;
  }
  ~WindowManager() {
    if (!process_) return;
    kill(process_, SIGTERM);
    waitpid(process_, nullptr, 0);
  }
  bool started() const { return process_ != 0; }

 private:
  pid_t process_ = 0;
};

}  // namespace

TEST_F(X11WindowTest, ListsWhatATaskbarShows) {
  X11TestWindow bottom(100, 80, 300, 200, kRed, "Bottom");
  X11TestWindow top(150, 90, 310, 210, kGreen, "ignored");
  X11TestWindow minimized(0, 0, 50, 50, kBlue, "Minimized");
  X11TestWindow panel(0, 0, 50, 50, kBlue, "Panel");
  X11TestWindow tool(0, 0, 50, 50, kBlue, "Tool");
  X11TestWindow elsewhere(0, 0, 50, 50, kBlue, "Other desktop");
  X11TestWindow everywhere(0, 0, 50, 50, kBlue, "All desktops");
  X11TestWindow untitled(0, 0, 50, 50, kBlue, "");
  X11TestWindow closed(0, 0, 50, 50, kBlue, "Closed");
  const Window closed_id = closed.id();
  closed.Close();

  bottom.SetNumbers("_NET_WM_PID", {static_cast<unsigned long>(getpid())});
  bottom.SetNumbers("_NET_FRAME_EXTENTS", {2, 3, 20, 5});
  top.SetText("_NET_WM_NAME", "UTF8_STRING", "Fenêtre \xF0\x9F\x8E\xAC");
  top.SetNumbers("_GTK_FRAME_EXTENTS", {10, 10, 8, 12});
  minimized.SetAtoms("_NET_WM_STATE", "_NET_WM_STATE_HIDDEN");
  panel.SetAtoms("_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK");
  tool.SetAtoms("_NET_WM_STATE", "_NET_WM_STATE_SKIP_TASKBAR");
  elsewhere.SetNumbers("_NET_WM_DESKTOP", {1});
  everywhere.SetNumbers("_NET_WM_DESKTOP", {0xFFFFFFFF});
  bottom.SetOnRoot("_NET_CURRENT_DESKTOP", {0}, XA_CARDINAL);
  bottom.SetOnRoot("_NET_CLIENT_LIST_STACKING",
                   {bottom.id(), panel.id(), tool.id(), elsewhere.id(), everywhere.id(),
                    untitled.id(), closed_id, minimized.id(), top.id()},
                   XA_WINDOW);
  const std::vector<WindowInfo> windows = X11WindowProvider().List();
  bottom.DeleteOnRoot("_NET_CLIENT_LIST_STACKING");
  bottom.DeleteOnRoot("_NET_CURRENT_DESKTOP");

  ASSERT_EQ(windows.size(), 4u);
  EXPECT_EQ(windows[0].handle, top.id());
  EXPECT_EQ(windows[0].title, "Fenêtre \xF0\x9F\x8E\xAC");
  EXPECT_EQ(windows[0].process_name, "");
  EXPECT_EQ(windows[0].x, 160);  // Without the shadow.
  EXPECT_EQ(windows[0].y, 98);
  EXPECT_EQ(windows[0].width, 290u);
  EXPECT_EQ(windows[0].height, 190u);
  EXPECT_FALSE(windows[0].is_minimized);
  EXPECT_EQ(windows[1].title, "Minimized");
  EXPECT_TRUE(windows[1].is_minimized);
  EXPECT_EQ(windows[2].title, "All desktops");
  EXPECT_EQ(windows[3].title, "Bottom");
  EXPECT_EQ(windows[3].process_name, "desktop_screen_recorder_test");
  EXPECT_EQ(windows[3].x, 98);  // With the title bar.
  EXPECT_EQ(windows[3].y, 60);
  EXPECT_EQ(windows[3].width, 305u);
  EXPECT_EQ(windows[3].height, 225u);
}

TEST_F(X11WindowTest, ListIsEmptyWithoutAWindowManager) {
  X11TestWindow window(0, 0, 50, 50, kRed);
  EXPECT_TRUE(X11WindowProvider().List().empty());
}

TEST_F(X11WindowTest, TitlesAreAlwaysValidUtf8) {
  X11TestWindow window(0, 0, 50, 50, kRed);
  window.SetOnRoot("_NET_CLIENT_LIST_STACKING", {window.id()}, XA_WINDOW);
  window.SetText("WM_NAME", "STRING", "caf\xE9");
  EXPECT_EQ(Find(window.id())->title, "café");
  window.SetText("_NET_WM_NAME", "UTF8_STRING", "a\xFF");
  EXPECT_EQ(Find(window.id())->title, "a\xEF\xBF\xBD");
  window.DeleteOnRoot("_NET_CLIENT_LIST_STACKING");
}

TEST_F(X11WindowTest, CapturesACoveredWindowThatIsPartlyOffScreen) {
  X11TestWindow window(-100, 100, 400, 300, kRed);
  X11TestWindow cover(0, 0, 800, 600, kBlue);
  PolledCapture capture = Capture(window.id());
  EXPECT_EQ(capture.size().width, 400u);
  EXPECT_EQ(capture.size().height, 300u);
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return Near(p.center_, kRed, 0); }));
  window.SetColor(kGreen);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return Near(p.center_, kGreen, 0); }));
  capture.Stop();
  EXPECT_EQ(probe.size_.width, 400u);
  EXPECT_FALSE(probe.error_);
}

TEST_F(X11WindowTest, LeavesOutTheShadow) {
  X11TestWindow window(100, 100, 200, 200, kBlue);
  window.SetNumbers("_GTK_FRAME_EXTENTS", {20, 20, 10, 30});
  X11WindowSource source(window.id(), false);
  window.Fill({20, 10, 160, 160}, kRed);
  const IPolledSource::Picture picture = source.Poll();
  ASSERT_TRUE(picture.buffer);
  EXPECT_EQ(picture.size.width, 160u);
  EXPECT_EQ(picture.size.height, 160u);
  EXPECT_TRUE(Near(PixelAt(picture.buffer.get(), 160, 0, 0), kRed, 0));
  EXPECT_TRUE(Near(PixelAt(picture.buffer.get(), 160, 159, 159), kRed, 0));
}

TEST_F(X11WindowTest, FollowsTheSize) {
  X11TestWindow window(100, 100, 400, 300, kRed);
  PolledCapture capture = Capture(window.id());
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.size_.width == 400; }));
  window.Resize(640, 200);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) {
    return p.size_.width == 640 && p.size_.height == 200 && Near(p.center_, kRed, 0);
  }));
  window.Resize(1, 1);  // Too small for a picture, not an error.
  std::this_thread::sleep_for(100ms);
  window.Resize(300, 300);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.size_.width == 300; }));
  capture.Stop();
  EXPECT_FALSE(probe.error_);
  EXPECT_FALSE(probe.closed_);
}

TEST_F(X11WindowTest, AHiddenWindowHasNoPictureUntilItIsShownAgain) {
  X11TestWindow window(100, 100, 400, 300, kRed);
  X11WindowSource source(window.id(), false);
  EXPECT_TRUE(source.Poll().buffer);
  window.Hide();
  const IPolledSource::Picture hidden = source.Poll();
  EXPECT_FALSE(hidden.buffer);
  EXPECT_FALSE(hidden.closed);
  window.SetColor(kGreen);
  window.Show();
  window.Hide();  // Faster than the capture can see.
  window.Show();
  const IPolledSource::Picture shown = source.Poll();
  ASSERT_TRUE(shown.buffer);
  EXPECT_TRUE(Near(PixelAt(shown.buffer.get(), 400, 200, 150), kGreen, 0));
}

TEST_F(X11WindowTest, ReportsAClosedWindow) {
  X11TestWindow window(100, 100, 400, 300, kRed);
  PolledCapture capture = Capture(window.id());
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.frames_ > 3; }));
  window.Close();
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.closed_; }));
  capture.Stop();
  EXPECT_FALSE(probe.error_);
}

TEST_F(X11WindowTest, RejectsWindowsThatCannotBeCaptured) {
  X11TestWindow window(100, 100, 400, 300, kRed);
  EXPECT_EQ(ErrorOf(1), ErrorCode::kWindowNotFound);
  EXPECT_EQ(ErrorOf(uint64_t{window.id()} + (uint64_t{1} << 32)), ErrorCode::kWindowNotFound);
  EXPECT_EQ(ErrorOf(XcbDisplay().root()), ErrorCode::kWindowNotFound);
  window.Hide();
  EXPECT_EQ(ErrorOf(window.id()), ErrorCode::kCaptureUnavailable);
}

TEST_F(X11WindowTest, ShowsTheCursorOnlyOverTheWindow) {
  X11TestWindow window(100, 100, 200, 200, kGreen);
  const auto cursor_pixels = [&](bool show_cursor) {
    X11WindowSource source(window.id(), show_cursor);
    const IPolledSource::Picture picture = source.Poll();
    int count = 0;
    for (uint32_t y = 0; y < 200; ++y) {
      for (uint32_t x = 0; x < 200; ++x) {
        count += !Near(PixelAt(picture.buffer.get(), 200, x, y), kGreen, 0);
      }
    }
    return count;
  };
  screen_->MovePointer(200, 200);
  EXPECT_GT(cursor_pixels(true), 10);
  EXPECT_EQ(cursor_pixels(false), 0);
  X11TestWindow cover(150, 150, 100, 100, kBlue);
  EXPECT_EQ(cursor_pixels(true), 0);
}

TEST_F(X11WindowTest, KeepsTheFocus) {
  X11TestWindow window(100, 100, 200, 200, kGreen);
  window.Focus();
  ASSERT_TRUE(window.HasFocus());
  {
    X11WindowSource source(window.id(), false);
    EXPECT_TRUE(window.HasFocus());
  }
  EXPECT_TRUE(window.HasFocus());
}

TEST_F(X11WindowTest, RecordsAWindowThatIsResizedAndClosed) {
  const TempDir dir;
  X11TestWindow window(100, 100, 401, 300, kRed);
  RecordingOptions options;
  options.output_path = dir.File("video.mp4");
  options.fps = 30;
  options.source = WindowTarget{window.id()};
  options.show_cursor = false;
  auto session =
      X11SessionFactory(std::make_shared<RandrMonitorProvider>(), nullptr).Create(options);
  std::atomic<bool> closed = false;
  session->Start(options, nullptr, [&] { closed = true; });
  std::this_thread::sleep_for(500ms);
  window.Resize(400, 100);
  std::this_thread::sleep_for(500ms);
  window.Close();
  EXPECT_TRUE(WaitFor([&] { return closed.load(); }));
  session->Stop();

  const DecodedVideo video = DecodeMp4(options.output_path);
  ASSERT_EQ(video.width, 400u);
  ASSERT_EQ(video.height, 300u);
  EXPECT_NEAR(video.seconds, 1.0, 0.25);
  EXPECT_TRUE(Near(video.frames.front().picture.At(200, 10), kRed, 6));
  // The smaller window is fitted into the same video, with black bars.
  EXPECT_TRUE(Near(video.frames.back().picture.At(200, 10), {0, 0, 0}, 6));
  EXPECT_TRUE(Near(video.frames.back().picture.At(200, 150), kRed, 6));
}

TEST_F(X11WindowTest, WorksWithARealWindowManager) {
  X11TestWindow window(200, 200, 400, 300, kRed, "Managed");
  PolledCapture capture = Capture(window.id());
  CaptureProbe probe(capture);
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.size_.height == 300; }));

  const WindowManager manager;
  if (!manager.started()) GTEST_SKIP() << "Install openbox.";
  ASSERT_TRUE(WaitFor([&] {
    const auto info = Find(window.id());
    return info && info->height > 300;
  }));
  // The window manager has put a frame around the window, with a title bar.
  const WindowInfo info = *Find(window.id());
  EXPECT_EQ(info.title, "Managed");
  EXPECT_TRUE(probe.WaitUntil(
      [&](auto& p) { return p.size_.width == info.width && p.size_.height == info.height; }));
  EXPECT_TRUE(Near(probe.center_, kRed, 0));

  window.Minimize();
  EXPECT_TRUE(WaitFor([&] { return Find(window.id())->is_minimized; }));
  // The window manager marks the window first and hides it a moment later.
  EXPECT_TRUE(WaitFor([&] { return ErrorOf(window.id()) == ErrorCode::kCaptureUnavailable; }));
  window.SetColor(kGreen);
  window.Show();
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return Near(p.center_, kGreen, 0); }));

  window.Close();
  EXPECT_TRUE(probe.WaitUntil([](auto& p) { return p.closed_; }));
  capture.Stop();
  EXPECT_FALSE(probe.error_);
}

}  // namespace test
}  // namespace desktop_screen_recorder
