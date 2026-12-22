#include "src/unsupported_backend.h"

#include <gtest/gtest.h>

#include <functional>

namespace desktop_screen_recorder {
namespace test {

TEST(UnsupportedBackendTest, EveryPartFailsWithUnsupportedPlatform) {
  const std::function<void()> calls[] = {
      [] { UnsupportedMonitorProvider().List(); },
      [] { UnsupportedWindowProvider().List(); },
      [] { UnsupportedAudioDeviceProvider().List(); },
      [] { UnsupportedScreenshotTaker().Take({}); },
      [] { CreateUnsupportedSession({}); },
  };
  for (const auto& call : calls) {
    try {
      call();
      ADD_FAILURE() << "should have thrown";
    } catch (const RecorderErrorException& e) {
      EXPECT_EQ(e.error().code, ErrorCode::kUnsupportedPlatform);
    }
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
