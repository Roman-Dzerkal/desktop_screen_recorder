#include "src/gst_frame_converter.h"

#include <gtest/gtest.h>

#include <utility>

#include "src/recorder_error.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

FrameSnapshot Snapshot(const TestFrame& frame, uint64_t sequence) {
  const CapturedFrame captured = frame.frame();
  return {GstBufferPtr(gst_buffer_ref(captured.buffer)), captured.info, captured.content, sequence};
}

YuvPicture Convert(GstFrameConverter& converter, const FrameSnapshot& frame) {
  return ReadPicture(converter.Process(frame), EncoderInputInfo(converter.output_size(), 30));
}

constexpr Rgb kBlack{0, 0, 0};
constexpr Rgb kWhite{255, 255, 255};
constexpr Rgb kOrange{230, 120, 20};

}  // namespace

TEST(GstFrameConverterTest, KeepsColors) {
  for (const Rgb color : {kBlack, kWhite, Rgb{255, 0, 0}, Rgb{0, 255, 0}, Rgb{0, 0, 255}, kOrange}) {
    GstFrameConverter converter({64, 48});
    const Rgb actual = Convert(converter, Snapshot(TestFrame(64, 48, color), 1)).At(30, 20);
    EXPECT_TRUE(Near(actual, color, 3)) << actual.r << "," << actual.g << "," << actual.b;
  }
}

TEST(GstFrameConverterTest, CutsAnOddRowAndColumnOffWithoutScaling) {
  TestFrame frame(65, 49, kBlack);
  frame.Fill({0, 0, 65, 24}, kWhite);
  GstFrameConverter converter({65, 49});
  EXPECT_EQ(converter.output_size().width, 64u);
  EXPECT_EQ(converter.output_size().height, 48u);
  const YuvPicture picture = Convert(converter, Snapshot(frame, 1));
  // A sharp edge: no row is a mix of both colors.
  EXPECT_TRUE(Near(picture.At(10, 23), kWhite, 3));
  EXPECT_TRUE(Near(picture.At(10, 24), kBlack, 3));
}

TEST(GstFrameConverterTest, ScalesTheWholeFrame) {
  TestFrame frame(640, 480, kBlack);
  frame.Fill({320, 240, 320, 240}, kOrange);
  GstFrameConverter converter({320, 240});
  const YuvPicture picture = Convert(converter, Snapshot(frame, 1));
  EXPECT_TRUE(Near(picture.At(80, 60), kBlack, 3));
  EXPECT_TRUE(Near(picture.At(240, 60), kBlack, 3));
  EXPECT_TRUE(Near(picture.At(318, 238), kOrange, 3));
}

TEST(GstFrameConverterTest, LetterboxesContentOfAnotherShape) {
  GstFrameConverter converter({320, 240});
  const YuvPicture picture = Convert(converter, Snapshot(TestFrame(320, 120, kOrange), 1));
  EXPECT_TRUE(Near(picture.At(160, 30), kBlack, 3));
  EXPECT_TRUE(Near(picture.At(160, 120), kOrange, 3));
  EXPECT_TRUE(Near(picture.At(160, 210), kBlack, 3));
}

TEST(GstFrameConverterTest, LeavesNoBarsWhenOnlyTheRoundingDiffers) {
  GstFrameConverter converter({1280, 636});  // 720p for 1920x955.
  const YuvPicture picture = Convert(converter, Snapshot(TestFrame(1918, 955, kWhite), 1));
  EXPECT_TRUE(Near(picture.At(0, 0), kWhite, 3));
  EXPECT_TRUE(Near(picture.At(1279, 635), kWhite, 3));
}

TEST(GstFrameConverterTest, CropsToTheContent) {
  TestFrame frame(320, 240, kBlack);
  frame.Fill({100, 50, 64, 48}, kOrange);
  FrameSnapshot snapshot = Snapshot(frame, 1);
  snapshot.content = {100, 50, 64, 48};
  GstFrameConverter converter({64, 48});
  const YuvPicture picture = Convert(converter, snapshot);
  EXPECT_TRUE(Near(picture.At(0, 0), kOrange, 3));
  EXPECT_TRUE(Near(picture.At(63, 47), kOrange, 3));
}

TEST(GstFrameConverterTest, ConvertsARepeatedFrameOnce) {
  GstFrameConverter converter({64, 48});
  GstBuffer* const first = converter.Process(Snapshot(TestFrame(64, 48, kWhite), 1));
  // The same sequence number: the pixels are not even looked at.
  EXPECT_EQ(converter.Process(Snapshot(TestFrame(64, 48, kBlack), 1)), first);
  const YuvPicture next = Convert(converter, Snapshot(TestFrame(64, 48, kBlack), 2));
  EXPECT_TRUE(Near(next.At(1, 1), kBlack, 3));
}

TEST(GstFrameConverterTest, AcceptsFramesOfAnyRate) {
  for (const auto& [numerator, denominator] : {std::pair{0, 1}, {60, 1}, {30000, 1001}}) {
    TestFrame frame(64, 48, kOrange);
    GST_VIDEO_INFO_FPS_N(&frame.info) = numerator;  // 0/1: a screen cast.
    GST_VIDEO_INFO_FPS_D(&frame.info) = denominator;
    GstFrameConverter converter({64, 48});
    EXPECT_TRUE(Near(Convert(converter, Snapshot(frame, 1)).At(30, 20), kOrange, 3));
  }
}

TEST(GstFrameConverterTest, RejectsAnEmptyFrame) {
  GstFrameConverter converter({64, 48});
  FrameSnapshot snapshot = Snapshot(TestFrame(64, 48, kWhite), 1);
  snapshot.content = {0, 0, 0, 0};
  EXPECT_THROW(converter.Process(snapshot), RecorderErrorException);
}

}  // namespace test
}  // namespace desktop_screen_recorder
