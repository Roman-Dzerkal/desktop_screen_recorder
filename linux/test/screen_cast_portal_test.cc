#include "src/screen_cast_portal.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <atomic>
#include <filesystem>
#include <future>
#include <optional>
#include <thread>

#include "src/recorder_error.h"
#include "test/fake_portal.h"
#include "test/fake_recording_session.h"  // WaitUntil

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

class ScreenCastPortalTest : public ::testing::Test {
 protected:
  ~ScreenCastPortalTest() override { g_object_unref(connection_); }

  // The error of Open(), or nothing if it succeeded.
  std::optional<ErrorCode> OpenError(const ScreenCastRequest& request = {}) {
    try {
      portal_.Open(request);
      return std::nullopt;
    } catch (const RecorderErrorException& e) {
      EXPECT_FALSE(e.error().message.empty());
      return e.error().code;
    }
  }

  PrivateBus bus_;
  std::optional<FakePortal> fake_{std::in_place, bus_};
  GDBusConnection* connection_ = bus_.Connect();
  ScreenCastPortal portal_{connection_};
};

}  // namespace

TEST_F(ScreenCastPortalTest, OpensTheSelectedStream) {
  const auto session = portal_.Open({});
  EXPECT_EQ(session->node_id(), 42u);
  EXPECT_EQ(session->restore_token(), "");
  ASSERT_EQ(write(fake_->pipewire_peer(), "x", 1), 1);
  char byte = 0;
  EXPECT_EQ(read(session->pipewire_fd(), &byte, 1), 1);
  EXPECT_EQ(byte, 'x');

  const auto selected = fake_->selected();
  EXPECT_EQ(selected.at("types"), "uint32 1");
  EXPECT_EQ(selected.at("cursor_mode"), "uint32 2");
  EXPECT_EQ(selected.count("persist_mode"), 0u) << "Nothing is remembered unless asked for";
  EXPECT_EQ(selected.count("restore_token"), 0u);
}

TEST_F(ScreenCastPortalTest, PassesTheRequest) {
  fake_->restore_token = "next";
  ScreenCastRequest request;
  request.windows = true;
  request.show_cursor = false;
  request.remember = true;
  request.restore_token = "last";
  EXPECT_EQ(portal_.Open(request)->restore_token(), "next");
  const auto selected = fake_->selected();
  EXPECT_EQ(selected.at("types"), "uint32 3");
  EXPECT_EQ(selected.at("cursor_mode"), "uint32 1");
  EXPECT_EQ(selected.at("persist_mode"), "uint32 2");
  EXPECT_EQ(selected.at("restore_token"), "'last'");
}

TEST_F(ScreenCastPortalTest, AsksOldPortalsOnlyForWhatTheySupport) {
  fake_->version = 3;
  fake_->source_types = 1;
  fake_->cursor_modes = 1;
  ScreenCastRequest request;
  request.windows = true;
  request.remember = true;
  request.restore_token = "last";
  EXPECT_EQ(OpenError(request), std::nullopt);
  const auto selected = fake_->selected();
  EXPECT_EQ(selected.at("types"), "uint32 1");
  EXPECT_EQ(selected.count("cursor_mode"), 0u);
  EXPECT_EQ(selected.count("persist_mode"), 0u);
  EXPECT_EQ(selected.count("restore_token"), 0u);
}

TEST_F(ScreenCastPortalTest, ClosedDialogIsSelectionCancelled) {
  fake_->response_codes["Start"] = 1;
  EXPECT_EQ(OpenError(), ErrorCode::kSelectionCancelled);
  EXPECT_TRUE(WaitUntil([&] { return fake_->closed_sessions() == 1; }));
  fake_->response_codes.clear();
  EXPECT_EQ(OpenError(), std::nullopt) << "The next recording must work";
}

TEST_F(ScreenCastPortalTest, RefusalsAreCaptureUnavailable) {
  for (const char* method : {"CreateSession", "SelectSources", "Start"}) {
    fake_->response_codes = {{method, 2}};
    EXPECT_EQ(OpenError(), ErrorCode::kCaptureUnavailable) << method;
  }
  fake_->response_codes.clear();
  fake_->has_stream = false;
  EXPECT_EQ(OpenError(), ErrorCode::kCaptureUnavailable);
}

TEST_F(ScreenCastPortalTest, MissingPortalIsUnsupportedPlatform) {
  fake_->source_types = 0;
  EXPECT_EQ(OpenError(), ErrorCode::kUnsupportedPlatform);
  fake_.reset();
  EXPECT_EQ(OpenError(), ErrorCode::kUnsupportedPlatform);
}

TEST_F(ScreenCastPortalTest, CancelClosesTheOpenDialog) {
  std::promise<void> open;
  fake_->on_dialog_open = [&] { open.set_value(); };
  auto error = std::async(std::launch::async, [&] { return OpenError(); });
  open.get_future().wait();
  EXPECT_EQ(error.wait_for(50ms), std::future_status::timeout) << "Waits for the user";
  portal_.Cancel();
  EXPECT_EQ(error.get(), ErrorCode::kSelectionCancelled);
  EXPECT_TRUE(WaitUntil([&] { return fake_->closed_requests() == 1; }));
  EXPECT_EQ(OpenError(), ErrorCode::kSelectionCancelled) << "Also every later one";
}

TEST_F(ScreenCastPortalTest, PortalThatDiesWhileTheDialogIsOpenDoesNotHang) {
  std::promise<void> open;
  fake_->on_dialog_open = [&] { open.set_value(); };
  auto error = std::async(std::launch::async, [&] { return OpenError(); });
  open.get_future().wait();
  fake_.reset();
  EXPECT_EQ(error.get(), ErrorCode::kCaptureUnavailable);
}

TEST_F(ScreenCastPortalTest, ReportsAClosedSessionOnce) {
  const auto session = portal_.Open({});
  std::atomic<int> closed = 0;
  session->SetClosedHandler([&] { ++closed; });
  EXPECT_FALSE(session->WaitUntilClosed(0ms));
  fake_->CloseSession();
  EXPECT_TRUE(session->WaitUntilClosed(2s));
  EXPECT_TRUE(WaitUntil([&] { return closed == 1; }));
  fake_.reset();  // The portal is gone too: nothing new.
  std::this_thread::sleep_for(50ms);
  EXPECT_EQ(closed, 1);
}

TEST_F(ScreenCastPortalTest, HandlerSetAfterTheSessionWasClosedIsCalled) {
  const auto session = portal_.Open({});
  fake_->CloseSession();
  ASSERT_TRUE(session->WaitUntilClosed(2s));
  int closed = 0;
  session->SetClosedHandler([&] { ++closed; });
  EXPECT_EQ(closed, 1);
}

TEST_F(ScreenCastPortalTest, EndsTheSessionWhenDestroyed) {
  auto session = portal_.Open({});
  EXPECT_EQ(fake_->closed_sessions(), 0);
  session.reset();
  EXPECT_TRUE(WaitUntil([&] { return fake_->closed_sessions() == 1; }));
}

TEST_F(ScreenCastPortalTest, SessionsDoNotLeakFiles) {
  portal_.Open({});
  const auto count = [] {
    return std::distance(std::filesystem::directory_iterator("/proc/self/fd"), {});
  };
  const auto before = count();
  for (int i = 0; i < 50; ++i) portal_.Open({});
  EXPECT_LE(count(), before + 1);
}

}  // namespace test
}  // namespace desktop_screen_recorder
