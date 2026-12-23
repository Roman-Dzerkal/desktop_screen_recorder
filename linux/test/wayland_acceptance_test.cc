// Records the real screen of a Wayland session through the portal and
// PipeWire, and prints what it costs. See CLAUDE.md for how to run it.

#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>
#include <optional>
#include <thread>

#include "src/restore_token_store.h"
#include "src/screen_cast_portal.h"
#include "src/stream_source.h"
#include "src/wayland_session_factory.h"
#include "test/acceptance_utils.h"
#include "test/temp_dir.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// Needs DSR_TEST_WAYLAND_TOKEN: a file for the restore token. The dialog of
// the system appears the first time, then the file repeats the choice.
class WaylandAcceptance : public ::testing::Test {
 protected:
  void SetUp() override {
    const char* token = std::getenv("DSR_TEST_WAYLAND_TOKEN");
    if (!token) GTEST_SKIP() << "Set DSR_TEST_WAYLAND_TOKEN to record the real screen.";
    recorder_.emplace([factory = WaylandSessionFactory(
                           std::make_shared<ScreenCastPortal>(),
                           std::make_shared<const PipeWireStreamSource>(),
                           std::make_shared<FileRestoreTokenStore>(token), nullptr)](
                          const RecordingOptions& options) { return factory.Create(options); });
  }

  RecordingOptions PickerOptions(uint32_t fps) const {
    RecordingOptions options = Options(dir_.File("video.mp4"), fps);
    options.source = SystemPickerTarget{/*reuse_selection=*/true};
    return options;
  }

  const TempDir dir_;
  std::optional<Recorder> recorder_;
};

}  // namespace

TEST_F(WaylandAcceptance, RecordsInRealTime) {
  for (const uint32_t fps : {15u, 24u, 30u, 60u}) {
    Measure(*recorder_, PickerOptions(fps), (std::to_string(fps) + "fps").c_str());
  }
  RecordingOptions options = PickerOptions(60);
  options.resolution = VideoResolution::kP720;
  Measure(*recorder_, options, "60fps720p");
}

TEST_F(WaylandAcceptance, DISABLED_TwoHundredRecordingsDoNotLeak) {
  ExpectNoLeaks(*recorder_, PickerOptions(60), 8, 25);
}

}  // namespace test
}  // namespace desktop_screen_recorder
