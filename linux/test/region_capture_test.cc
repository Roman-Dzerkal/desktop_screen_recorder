#include "src/region_capture.h"

#include <gtest/gtest.h>

#include <vector>

#include "test/fake_capture.h"

namespace desktop_screen_recorder {
namespace test {

TEST(RegionCaptureTest, ShowsTheRegionOfEveryFrame) {
  FakeCaptureControl control;
  RegionCapture capture(std::make_unique<FakeCapture>(&control), {10, 8, 40, 30});
  EXPECT_EQ(capture.size().width, 40u);
  EXPECT_EQ(capture.size().height, 30u);
  std::vector<FrameRect> frames;
  int closed = 0;
  capture.Start([&](const CapturedFrame& frame) { frames.push_back(frame.content); },
                [](const RecorderError&) {}, [&] { ++closed; });

  // Content that does not start in the corner, then a source that shrank.
  const TestFrame picture(100, 100, {0, 0, 0});
  CapturedFrame frame = picture.frame();
  frame.content = {5, 7, 64, 48};
  control.on_frame(frame);
  frame.content = {0, 0, 30, 20};
  control.on_frame(frame);
  frame.content = {0, 0, 10, 8};  // Nothing of the region is left.
  control.on_frame(frame);

  const FrameRect expected[] = {{10, 8, 40, 30}, {15, 15, 40, 30}, {10, 8, 20, 12}};
  ASSERT_EQ(frames.size(), 3u);
  for (int i = 0; i < 3; ++i) {
    EXPECT_EQ(frames[i].x, expected[i].x) << i;
    EXPECT_EQ(frames[i].y, expected[i].y) << i;
    EXPECT_EQ(frames[i].width, expected[i].width) << i;
    EXPECT_EQ(frames[i].height, expected[i].height) << i;
  }
  control.on_closed();
  EXPECT_EQ(closed, 1);
  capture.Stop();
  EXPECT_TRUE(control.stopped);
}

TEST(RegionCaptureTest, RegionMustFitInside) {
  FakeCaptureControl control;  // 64x48.
  const auto create = [&](FrameRect region) {
    RegionCapture(std::make_unique<FakeCapture>(&control), region);
  };
  EXPECT_NO_THROW(create({0, 0, 64, 48}));
  EXPECT_NO_THROW(create({62, 46, 2, 2}));
  for (const FrameRect& region : {FrameRect{1, 0, 64, 48}, FrameRect{0, 1, 64, 48},
                                  FrameRect{0, 0, 1, 10}, FrameRect{UINT32_MAX - 1, 0, 10, 10}}) {
    try {
      create(region);
      ADD_FAILURE() << "should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kInvalidRegion);
    }
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
