#include "src/wayland_capture_factory.h"

#include <gtest/gtest.h>

#include <thread>

#include "src/linux_session_factory.h"
#include "test/fake_audio_source.h"
#include "test/fake_screen_cast.h"
#include "test/temp_dir.h"
#include "test/video_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class WaylandCaptureFactoryTest : public ::testing::Test {
 protected:
  static RecordingOptions Options(CaptureTarget source, std::string path = "unused.mp4") {
    RecordingOptions options;
    options.output_path = std::move(path);
    options.fps = 30;
    options.source = std::move(source);
    return options;
  }

  std::optional<ErrorCode> CreateError(const RecordingOptions& options) {
    try {
      factory_.Create(options);
      return std::nullopt;
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
  }

  FakeScreenCast cast_;
  std::optional<RecorderError> audio_error_;
  std::shared_ptr<FakeTokenStore> tokens_ = std::make_shared<FakeTokenStore>();
  // With the sessions, to see what fails before the dialog opens.
  LinuxSessionFactory factory_{
      std::make_shared<WaylandCaptureFactory>(std::make_shared<FakeScreenCastPortal>(&cast_),
                                              std::make_shared<FakeStreamSource>(&cast_), tokens_),
      [this](const AudioCaptureOptions&) {
        if (audio_error_) throw RecorderErrorException(*audio_error_);
        std::vector<std::unique_ptr<IAudioSource>> sources;
        sources.push_back(std::make_unique<FakeAudioSource>());
        return sources;
      }};
};

}  // namespace

TEST_F(WaylandCaptureFactoryTest, RecordsWhatTheUserPicked) {
  const TempDir dir;
  cast_.first_frame.emplace(320, 240, Rgb{0, 0, 0});
  cast_.first_frame->Fill({100, 50, 128, 96}, {200, 40, 40});
  cast_.first_crop = FrameRect{100, 50, 128, 96};
  const RecordingOptions options = Options(SystemPickerTarget{}, dir.File("a.mp4"));
  auto session = factory_.Create(options);
  session->Start(options, [](const RecorderError& e) { ADD_FAILURE() << e.message; }, [] {});
  std::this_thread::sleep_for(500ms);
  const RecordingSummary summary = session->Stop();
  EXPECT_EQ(summary.width, 128u);
  EXPECT_EQ(summary.height, 96u);
  session.reset();
  EXPECT_EQ(cast_.sessions, 0);

  const DecodedVideo video = DecodeMp4(options.output_path);
  EXPECT_GE(video.frames.size(), 14u) << "A static window is repeated";
  for (const auto& [x, y] : {std::pair{2, 2}, {64, 48}, {125, 93}}) {
    EXPECT_TRUE(Near(video.frames.back().picture.At(x, y), {200, 40, 40}, 12)) << x << "," << y;
  }
}

TEST_F(WaylandCaptureFactoryTest, MonitorWithoutIdAsksForAMonitor) {
  RecordingOptions options = Options(MonitorTarget{});
  options.show_cursor = false;
  EXPECT_EQ(CreateError(options), std::nullopt);
  ASSERT_EQ(cast_.requests.size(), 1u);
  EXPECT_TRUE(cast_.requests[0].monitors);
  EXPECT_FALSE(cast_.requests[0].windows);
  EXPECT_FALSE(cast_.requests[0].show_cursor);
  EXPECT_FALSE(cast_.requests[0].remember);
  EXPECT_EQ(tokens_->saved, 0);
}

TEST_F(WaylandCaptureFactoryTest, PickerAsksForMonitorsAndWindowsEveryTime) {
  tokens_->token = "old";
  EXPECT_EQ(CreateError(Options(SystemPickerTarget{})), std::nullopt);
  ASSERT_EQ(cast_.requests.size(), 1u);
  EXPECT_TRUE(cast_.requests[0].monitors);
  EXPECT_TRUE(cast_.requests[0].windows);
  EXPECT_TRUE(cast_.requests[0].show_cursor);
  EXPECT_FALSE(cast_.requests[0].remember);
  EXPECT_EQ(cast_.requests[0].restore_token, "");
  EXPECT_EQ(tokens_->token, "old");
}

TEST_F(WaylandCaptureFactoryTest, ReusedSelectionPassesTheTokenAndKeepsTheNextOne) {
  tokens_->token = "first";
  cast_.restore_token = "second";
  EXPECT_EQ(CreateError(Options(SystemPickerTarget{true})), std::nullopt);
  EXPECT_TRUE(cast_.requests.at(0).remember);
  EXPECT_EQ(cast_.requests[0].restore_token, "first");
  EXPECT_EQ(tokens_->token, "second");
}

TEST_F(WaylandCaptureFactoryTest, CancelledDialogKeepsTheRememberedSelection) {
  tokens_->token = "first";
  cast_.open_error = RecorderError{ErrorCode::kSelectionCancelled, "", std::nullopt};
  EXPECT_EQ(CreateError(Options(SystemPickerTarget{true})), ErrorCode::kSelectionCancelled);
  EXPECT_EQ(tokens_->token, "first");
}

TEST_F(WaylandCaptureFactoryTest, RegionIsCutFromThePickedMonitor) {
  EXPECT_EQ(CreateError(Options(RegionTarget{"", {0, 0, 64, 48}})), std::nullopt);
  EXPECT_FALSE(cast_.requests.at(0).windows);
  cast_.first_frame.emplace(64, 48, Rgb{0, 0, 0});
  EXPECT_EQ(CreateError(Options(RegionTarget{"", {0, 0, 65, 48}})), ErrorCode::kInvalidRegion);
  EXPECT_EQ(cast_.sessions, 0);
}

TEST_F(WaylandCaptureFactoryTest, SourcesWithAnIdAreUnsupportedWithoutADialog) {
  for (const CaptureTarget& target :
       {CaptureTarget(MonitorTarget{"DP-1"}), CaptureTarget(WindowTarget{7}),
        CaptureTarget(RegionTarget{"DP-1", {0, 0, 10, 10}})}) {
    EXPECT_EQ(CreateError(Options(target)), ErrorCode::kUnsupportedPlatform);
  }
  EXPECT_TRUE(cast_.requests.empty());
}

TEST_F(WaylandCaptureFactoryTest, FailsBeforeTheDialogWhenItCannotRecord) {
  RecordingOptions options = Options(SystemPickerTarget{});
  options.audio = AudioCaptureOptions{true, std::nullopt, "sound.mp3"};
  EXPECT_EQ(CreateError(options), ErrorCode::kInvalidOutputPath);
  options.audio->separate_audio_path.clear();
  audio_error_ = RecorderError{ErrorCode::kAudioDeviceNotFound, "", std::nullopt};
  EXPECT_EQ(CreateError(options), ErrorCode::kAudioDeviceNotFound);
  cast_.stream_error = RecorderError{ErrorCode::kCaptureUnavailable, "", std::nullopt};
  EXPECT_EQ(CreateError(Options(SystemPickerTarget{})), ErrorCode::kCaptureUnavailable);
  EXPECT_TRUE(cast_.requests.empty());
}

}  // namespace test
}  // namespace desktop_screen_recorder
