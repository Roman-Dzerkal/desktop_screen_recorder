#include "src/presence_watched_capture.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "test/fake_capture.h"

namespace desktop_screen_recorder {
namespace test {
namespace {

using namespace std::chrono_literals;

bool WaitFor(const std::function<bool()>& condition) {
  for (int i = 0; i < 200 && !condition(); ++i) std::this_thread::sleep_for(10ms);
  return condition();
}

struct Watch {
  FakeCaptureControl control;
  std::atomic<bool> present{true};
  std::atomic<int> closed{0};
  std::atomic<int> errors{0};
  std::atomic<int> frames{0};
  std::unique_ptr<PresenceWatchedCapture> capture;

  explicit Watch(int misses = 2) {
    capture = std::make_unique<PresenceWatchedCapture>(
        std::make_unique<FakeCapture>(&control), [this] { return present.load(); }, 10ms, misses);
    capture->Start([this](const CapturedFrame&) { ++frames; },
                   [this](const RecorderError&) { ++errors; }, [this] { ++closed; });
  }
};

TEST(PresenceWatchedCaptureTest, PassesFramesAndStopsTheSource) {
  Watch watch;
  EXPECT_EQ(watch.frames, 1);
  watch.capture->Stop();
  EXPECT_EQ(watch.control.stopped, 1);
  EXPECT_EQ(watch.closed, 0);
}

TEST(PresenceWatchedCaptureTest, ReportsAGoneSourceAsClosedOnce) {
  Watch watch;
  watch.present = false;
  ASSERT_TRUE(WaitFor([&] { return watch.closed == 1; }));
  watch.control.on_closed();  // The source notices too: still one report.
  std::this_thread::sleep_for(50ms);
  EXPECT_EQ(watch.closed, 1);
  EXPECT_EQ(watch.errors, 0);
}

TEST(PresenceWatchedCaptureTest, AShortAbsenceIsNotAClose) {
  Watch watch(/*misses=*/1000);
  watch.present = false;
  std::this_thread::sleep_for(100ms);
  watch.present = true;
  std::this_thread::sleep_for(50ms);
  EXPECT_EQ(watch.closed, 0);
}

TEST(PresenceWatchedCaptureTest, TheSourceCanReportTheCloseFirst) {
  Watch watch;
  watch.control.on_closed();
  watch.present = false;
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(watch.closed, 1);
}

TEST(PresenceWatchedCaptureTest, AnErrorEndsTheWatch) {
  Watch watch;
  watch.control.on_error({ErrorCode::kCaptureUnavailable, "broken", std::nullopt});
  watch.present = false;
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(watch.errors, 1);
  EXPECT_EQ(watch.closed, 0);
}

TEST(PresenceWatchedCaptureTest, NothingIsReportedAfterStop) {
  Watch watch;
  watch.capture->Stop();
  watch.present = false;
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(watch.closed, 0);
}

}  // namespace
}  // namespace test
}  // namespace desktop_screen_recorder
