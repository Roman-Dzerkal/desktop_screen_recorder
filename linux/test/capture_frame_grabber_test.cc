#include "src/capture_frame_grabber.h"

#include <gtest/gtest.h>

#include <functional>
#include <optional>
#include <thread>

#include "src/randr_monitor_provider.h"
#include "src/x11_capture_factory.h"
#include "test/image_test_utils.h"
#include "test/x11_test_screen.h"
#include "test/x11_test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

// Runs |script| with the handlers on a thread of its own.
class ScriptedCaptures final : public ICaptureFactory {
 public:
  struct Handlers {
    ICaptureSource::FrameHandler on_frame;
    ICaptureSource::ErrorHandler on_error;
    ICaptureSource::ClosedHandler on_closed;
  };
  using Script = std::function<void(const Handlers&)>;

  explicit ScriptedCaptures(Script script) : script_(std::move(script)) {}

  std::unique_ptr<ICaptureSource> Create(const CaptureTarget&,
                                         const CaptureOptions& options) const override {
    show_cursor = options.show_cursor;
    return std::make_unique<Capture>(script_);
  }

  mutable std::optional<bool> show_cursor;

 private:
  class Capture final : public ICaptureSource {
   public:
    explicit Capture(Script script) : script_(std::move(script)) {}
    ~Capture() override { Stop(); }
    VideoSize size() const override { return {8, 8}; }
    void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override {
      thread_ = std::thread([script = script_, handlers = Handlers{on_frame, on_error, on_closed}] {
        script(handlers);
      });
    }
    void Stop() override {
      if (thread_.joinable()) thread_.join();
    }

   private:
    Script script_;
    std::thread thread_;
  };

  const Script script_;
};

BgraImage Grab(ScriptedCaptures::Script script, std::chrono::milliseconds settle = 0ms,
               CaptureTarget target = MonitorTarget{},
               VideoResolution resolution = VideoResolution::kOriginal) {
  return CaptureFrameGrabber(std::make_shared<ScriptedCaptures>(std::move(script)), settle, 200ms)
      .Grab(target, true, resolution);
}

template <typename Action>
std::optional<ErrorCode> CodeOf(Action action) {
  try {
    action();
    return std::nullopt;
  } catch (const RecorderErrorException& e) {
    return e.error().code;
  }
}

constexpr Rgb kRed{200, 30, 30};
constexpr Rgb kGreen{30, 200, 30};
constexpr Rgb kBlue{30, 30, 200};

class X11FrameGrabberTest : public X11Test {
 protected:
  BgraImage Shot(const CaptureTarget& target, bool show_cursor = false,
                 VideoResolution resolution = VideoResolution::kOriginal) {
    return CaptureFrameGrabber(
               std::make_shared<X11CaptureFactory>(std::make_shared<RandrMonitorProvider>()))
        .Grab(target, show_cursor, resolution);
  }
};

}  // namespace

TEST(CaptureFrameGrabberTest, CutsTheContentOutOfTheFrame) {
  const BgraImage image = Grab([](const auto& capture) {
    TestFrame frame(64, 48, kRed);
    frame.Fill({10, 20, 31, 15}, kGreen);
    CapturedFrame captured = frame.frame();
    captured.content = {10, 20, 31, 15};
    capture.on_frame(captured);
  });
  ASSERT_EQ(image.width, 31u);  // Odd sizes stay as they are.
  ASSERT_EQ(image.height, 15u);
  ASSERT_EQ(image.pixels.size(), size_t{31} * 15 * 4);
  for (const auto& [x, y] : {std::pair{0u, 0u}, {30u, 0u}, {0u, 14u}, {30u, 14u}, {15u, 7u}}) {
    EXPECT_TRUE(Near(PixelOf(image, x, y), kGreen, 0)) << x << "," << y;
  }
  for (size_t i = 3; i < image.pixels.size(); i += 4) ASSERT_EQ(image.pixels[i], 255);
}

TEST(CaptureFrameGrabberTest, TransparencyIsDropped) {
  const BgraImage image = Grab([](const auto& capture) {
    GstVideoInfo info;
    gst_video_info_set_format(&info, GST_VIDEO_FORMAT_BGRA, 16, 16);
    const GstBufferPtr buffer(
        gst_buffer_new_allocate(nullptr, GST_VIDEO_INFO_SIZE(&info), nullptr));
    gst_buffer_memset(buffer.get(), 0, 100, GST_VIDEO_INFO_SIZE(&info));
    capture.on_frame({buffer.get(), info, {0, 0, 16, 16}});
  });
  EXPECT_TRUE(Near(PixelOf(image, 8, 8), {100, 100, 100}, 0));
  EXPECT_EQ(image.pixels[3], 255);
}

TEST(CaptureFrameGrabberTest, ScalesDownButNeverUp) {
  const auto big = [](const auto& capture) {
    TestFrame frame(1920, 1080, kRed);
    frame.Fill({960, 0, 960, 1080}, kBlue);
    capture.on_frame(frame.frame());
  };
  const BgraImage small = Grab(big, 0ms, MonitorTarget{}, VideoResolution::kP720);
  ASSERT_EQ(small.width, 1280u);
  ASSERT_EQ(small.height, 720u);
  EXPECT_TRUE(Near(PixelOf(small, 100, 360), kRed, 1));
  EXPECT_TRUE(Near(PixelOf(small, 1200, 360), kBlue, 1));
  EXPECT_EQ(Grab(big, 0ms, MonitorTarget{}, VideoResolution::kP2160).width, 1920u);
}

TEST(CaptureFrameGrabberTest, TakesThePictureAfterItHasSettled) {
  const auto fading = [](const auto& capture) {
    capture.on_frame(TestFrame(16, 16, kRed).frame());
    std::this_thread::sleep_for(50ms);
    capture.on_frame(TestFrame(16, 16, kGreen).frame());
    std::this_thread::sleep_for(50ms);
    capture.on_frame(TestFrame(16, 16, kBlue).frame());
  };
  EXPECT_TRUE(Near(PixelOf(Grab(fading, 150ms), 8, 8), kBlue, 0));
}

TEST(CaptureFrameGrabberTest, DoesNotWaitForeverForAMovingPicture) {
  const auto start = std::chrono::steady_clock::now();
  Grab(
      [](const auto& capture) {
        for (int i = 0; i < 75; ++i) {
          capture.on_frame(TestFrame(16, 16, kRed).frame());
          std::this_thread::sleep_for(20ms);
        }
      },
      300ms);
  EXPECT_LT(std::chrono::steady_clock::now() - start, 2500ms);
}

TEST(CaptureFrameGrabberTest, ReportsWhyThereIsNoPicture) {
  const auto closes = [](const auto& capture) { capture.on_closed(); };
  EXPECT_EQ(CodeOf([&] { Grab(closes, 0ms, WindowTarget{1}); }), ErrorCode::kWindowNotFound);
  EXPECT_EQ(CodeOf([&] { Grab(closes); }), ErrorCode::kMonitorNotFound);
  EXPECT_EQ(CodeOf([] {
              Grab([](const auto& capture) {
                capture.on_error({ErrorCode::kRecordingFailed, "broken", std::nullopt});
              });
            }),
            ErrorCode::kRecordingFailed);
  EXPECT_EQ(CodeOf([] { Grab([](const auto&) {}); }), ErrorCode::kCaptureUnavailable);
}

TEST(CaptureFrameGrabberTest, PassesTheCursorOption) {
  const auto captures = std::make_shared<ScriptedCaptures>(
      [](const auto& capture) { capture.on_frame(TestFrame(8, 8, kRed).frame()); });
  CaptureFrameGrabber grabber(captures);
  grabber.Grab(MonitorTarget{}, false, VideoResolution::kOriginal);
  EXPECT_EQ(captures->show_cursor, false);
  grabber.Grab(MonitorTarget{}, true, VideoResolution::kOriginal);
  EXPECT_EQ(captures->show_cursor, true);
}

TEST_F(X11FrameGrabberTest, TakesAMonitorARegionAndAWindow) {
  screen_->Fill(kRed);
  screen_->Fill({100, 100, 51, 41}, kBlue);
  const BgraImage monitor = Shot(MonitorTarget{});
  EXPECT_EQ(monitor.width, screen_->width());
  EXPECT_EQ(monitor.height, screen_->height());
  EXPECT_TRUE(Near(PixelOf(monitor, 99, 100), kRed, 0));
  EXPECT_TRUE(Near(PixelOf(monitor, 100, 100), kBlue, 0));

  const BgraImage region = Shot(RegionTarget{"", {100, 100, 51, 41}});
  ASSERT_EQ(region.width, 51u);
  ASSERT_EQ(region.height, 41u);
  EXPECT_TRUE(Near(PixelOf(region, 0, 0), kBlue, 0));
  EXPECT_TRUE(Near(PixelOf(region, 50, 40), kBlue, 0));

  X11TestWindow window(300, 300, 201, 101, kGreen);
  const X11TestWindow cover(350, 300, 200, 200, kRed);
  const BgraImage picture = Shot(WindowTarget{window.id()});
  ASSERT_EQ(picture.width, 201u);
  ASSERT_EQ(picture.height, 101u);
  EXPECT_TRUE(Near(PixelOf(picture, 150, 50), kGreen, 0)) << "Covered by another window";
  window.Hide();
  EXPECT_EQ(CodeOf([&] { Shot(WindowTarget{window.id()}); }), ErrorCode::kCaptureUnavailable);
}

TEST_F(X11FrameGrabberTest, ShowsTheCursorOnlyWhenAskedTo) {
  screen_->Fill(kGreen);
  screen_->MovePointer(400, 400);
  const RegionTarget around{"", {380, 380, 40, 40}};
  const auto changed = [&](bool show_cursor) {
    const BgraImage image = Shot(around, show_cursor);
    int count = 0;
    for (uint32_t y = 0; y < 40; ++y) {
      for (uint32_t x = 0; x < 40; ++x) count += !Near(PixelOf(image, x, y), kGreen, 0);
    }
    return count;
  };
  EXPECT_EQ(changed(false), 0);
  EXPECT_GT(changed(true), 10);
}

}  // namespace test
}  // namespace desktop_screen_recorder
