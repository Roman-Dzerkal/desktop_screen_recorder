#include <gtest/gtest.h>

#include <chrono>
#include <thread>

#include "src/d3d11_device.h"
#include "src/mf_video_encoder.h"
#include "src/recording_session.h"
#include "src/wgc_capture.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

constexpr double kHnsPerSecond = 10'000'000.0;

class RecordingSessionTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    if (!WgcCapture::IsSupported()) {
      GTEST_SKIP() << "Windows Graphics Capture is not supported here.";
    }
  }

  // Records the primary monitor for |length| at |fps| into |path|.
  static RecordingSummary Record(const std::wstring& path, uint32_t fps,
                                 std::chrono::milliseconds length) {
    auto device = CreateD3D11Device();
    RecordingSession session(WgcCapture::ForPrimaryMonitor(device),
                             std::make_unique<MfVideoEncoder>(device), device);
    int errors = 0;
    session.Start({path, fps}, [&](const RecorderError&) { ++errors; }, nullptr);
    std::this_thread::sleep_for(length);
    RecordingSummary summary = session.Stop();
    EXPECT_EQ(errors, 0);
    return summary;
  }
};

}  // namespace

TEST_F(RecordingSessionTest, RecordsPrimaryMonitorToMp4) {
  TempFile file(L"session.mp4");
  const RecordingSummary summary = Record(file.path(), 30, 2s);

  // The timeline follows wall-clock time even on a static screen.
  const double seconds = summary.duration_hns / kHnsPerSecond;
  EXPECT_NEAR(seconds, 2.0, 0.25);
  EXPECT_EQ(summary.width % 2, 0u);
  EXPECT_EQ(summary.height % 2, 0u);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_EQ(info.subtype, MFVideoFormat_H264);
  EXPECT_EQ(info.width, summary.width);
  EXPECT_EQ(info.height, summary.height);
  EXPECT_NEAR(info.duration_hns / kHnsPerSecond, seconds, 0.1);
  // Constant frame rate: roughly fps * seconds frames, allowing for skips.
  EXPECT_GE(info.frames, 50);
  EXPECT_LE(info.frames, 62);
}

TEST_F(RecordingSessionTest, StopRightAfterStartProducesValidFile) {
  TempFile file(L"short.mp4");
  const RecordingSummary summary = Record(file.path(), 60, 0ms);
  EXPECT_GT(summary.duration_hns, 0);

  Mp4Info info;
  ASSERT_TRUE(InspectMp4(file.path(), &info));
  EXPECT_GE(info.frames, 1);
}

TEST_F(RecordingSessionTest, InvalidPathFailsBeforeCapture) {
  TempFile dir(L"missing_dir");
  auto device = CreateD3D11Device();
  RecordingSession session(WgcCapture::ForPrimaryMonitor(device),
                           std::make_unique<MfVideoEncoder>(device), device);
  try {
    session.Start({dir.path() + L"\\video.mp4", 30}, nullptr, nullptr);
    FAIL() << "Start() should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kInvalidOutputPath);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
