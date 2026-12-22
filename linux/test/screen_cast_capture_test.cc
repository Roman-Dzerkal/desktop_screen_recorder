#include "src/screen_cast_capture.h"

#include <gtest/gtest.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "test/fake_recording_session.h"  // WaitUntil
#include "test/fake_screen_cast.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class ScreenCastCaptureTest : public ::testing::Test {
 protected:
  std::unique_ptr<ScreenCastCapture> Create() {
    return std::make_unique<ScreenCastCapture>(std::make_unique<FakeScreenCastSession>(&cast_),
                                               FakeStreamSource(&cast_));
  }

  void Start(ICaptureSource& capture) {
    capture.Start(
        [this](const CapturedFrame& frame) {
          std::lock_guard lock(mutex_);
          frames_.push_back(frame.content);
          widths_.push_back(GST_VIDEO_INFO_WIDTH(&frame.info));
        },
        [this](const RecorderError& error) {
          EXPECT_EQ(error.code, ErrorCode::kRecordingFailed);
          ++errors_;
        },
        [this] { ++closed_; });
  }

  size_t Frames() {
    std::lock_guard lock(mutex_);
    return frames_.size();
  }

  FakeScreenCast cast_;
  std::mutex mutex_;
  std::vector<FrameRect> frames_;
  std::vector<int> widths_;
  std::atomic<int> errors_ = 0;
  std::atomic<int> closed_ = 0;
};

void ExpectRect(const FrameRect& actual, const FrameRect& expected) {
  EXPECT_EQ(actual.x, expected.x);
  EXPECT_EQ(actual.y, expected.y);
  EXPECT_EQ(actual.width, expected.width);
  EXPECT_EQ(actual.height, expected.height);
}

}  // namespace

TEST_F(ScreenCastCaptureTest, KnowsTheSizeAndDeliversTheFirstFrameOnStart) {
  const auto capture = Create();
  EXPECT_EQ(capture->size().width, 64u);
  EXPECT_EQ(capture->size().height, 48u);
  Start(*capture);
  ASSERT_EQ(Frames(), 1u) << "A static screen sends no other frame";
  ExpectRect(frames_[0], {0, 0, 64, 48});
  cast_.Push(TestFrame(64, 48, {0, 0, 0}));
  EXPECT_TRUE(WaitUntil([&] { return Frames() == 2; }));
}

TEST_F(ScreenCastCaptureTest, WindowIsTheCroppedPartAndFollowsItsSize) {
  cast_.first_crop = FrameRect{4, 6, 30, 20};
  const auto capture = Create();
  EXPECT_EQ(capture->size().width, 30u);
  EXPECT_EQ(capture->size().height, 20u);
  Start(*capture);
  cast_.Push(TestFrame(64, 48, {0, 0, 0}), FrameRect{0, 0, 50, 40});
  ASSERT_TRUE(WaitUntil([&] { return Frames() == 2; }));
  ExpectRect(frames_[0], {4, 6, 30, 20});
  ExpectRect(frames_[1], {0, 0, 50, 40});
}

TEST_F(ScreenCastCaptureTest, FollowsAStreamOfAnotherSize) {
  const auto capture = Create();
  Start(*capture);
  cast_.Push(TestFrame(128, 96, {0, 0, 0}));
  ASSERT_TRUE(WaitUntil([&] { return Frames() == 2; }));
  EXPECT_EQ(widths_[1], 128);
  ExpectRect(frames_[1], {0, 0, 128, 96});
}

TEST_F(ScreenCastCaptureTest, SkipsEmptyFramesAndClipsTheCrop) {
  const auto capture = Create();
  Start(*capture);
  cast_.Push(TestFrame(64, 48, {0, 0, 0}), FrameRect{0, 0, 0, 0});
  std::this_thread::sleep_for(30ms);
  cast_.Push(TestFrame(64, 48, {0, 0, 0}), FrameRect{60, 40, 100, 100});
  ASSERT_TRUE(WaitUntil([&] { return Frames() == 2; }));
  ExpectRect(frames_[1], {60, 40, 4, 8});
}

TEST_F(ScreenCastCaptureTest, ReportsTheClosedSourceOnce) {
  const auto capture = Create();
  Start(*capture);
  cast_.Close();
  EXPECT_EQ(closed_, 1);
  cast_.Break();
  std::this_thread::sleep_for(20ms);
  EXPECT_EQ(closed_, 1);
  EXPECT_EQ(errors_, 0);
}

TEST_F(ScreenCastCaptureTest, StreamThatBreaksJustBeforeTheSourceClosesIsClosed) {
  const auto capture = Create();
  Start(*capture);
  std::thread breaking([&] { cast_.Break(); });
  std::this_thread::sleep_for(50ms);
  cast_.Close();
  breaking.join();
  EXPECT_EQ(closed_, 1);
  EXPECT_EQ(errors_, 0);
}

TEST_F(ScreenCastCaptureTest, EndOfTheStreamIsAClosedSource) {
  const auto capture = Create();
  Start(*capture);
  gst_app_src_end_of_stream(GST_APP_SRC(cast_.source.get()));
  EXPECT_TRUE(WaitUntil([&] { return closed_ == 1; }));
}

TEST_F(ScreenCastCaptureTest, BrokenStreamIsAnError) {
  const auto capture = Create();
  Start(*capture);
  cast_.Break();
  EXPECT_EQ(errors_, 1);
  EXPECT_EQ(closed_, 0);
}

TEST_F(ScreenCastCaptureTest, ClosedBeforeStartIsReportedByStart) {
  const auto capture = Create();
  cast_.Close();
  Start(*capture);
  EXPECT_EQ(Frames(), 1u) << "The frame that was captured is not lost";
  EXPECT_EQ(closed_, 1);
}

TEST_F(ScreenCastCaptureTest, NoHandlerIsCalledAfterStop) {
  const auto capture = Create();
  Start(*capture);
  capture->Stop();
  capture->Stop();
  cast_.Close();
  EXPECT_EQ(closed_, 0);
  EXPECT_EQ(Frames(), 1u);
}

TEST_F(ScreenCastCaptureTest, StreamThatBreaksBeforeTheFirstFrameIsCaptureUnavailable) {
  cast_.first_frame.reset();
  std::thread breaking([&] {
    std::this_thread::sleep_for(100ms);
    cast_.Break();
  });
  try {
    Create();
    ADD_FAILURE() << "should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kCaptureUnavailable);
  }
  breaking.join();
  EXPECT_EQ(cast_.sessions, 0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
