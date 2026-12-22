#include "src/display_server.h"

#include <gtest/gtest.h>

#include "src/backend.h"

namespace desktop_screen_recorder {
namespace test {

TEST(DisplayServerTest, WaylandWinsOverXWayland) {
  EXPECT_EQ(DisplayServerFor("wayland-0"), DisplayServer::kWayland);
  EXPECT_EQ(DisplayServerFor(""), DisplayServer::kX11);
  EXPECT_EQ(DisplayServerFor(nullptr), DisplayServer::kX11);
}

TEST(DisplayServerTest, EveryBackendIsComplete) {
  for (const DisplayServer server : {DisplayServer::kX11, DisplayServer::kWayland}) {
    const Backend backend = CreateBackend(server);
    EXPECT_TRUE(backend.monitors);
    EXPECT_TRUE(backend.windows);
    EXPECT_TRUE(backend.audio_devices);
    EXPECT_TRUE(backend.screenshots);
    EXPECT_TRUE(backend.session_factory);
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
