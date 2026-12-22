#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREENSHOT_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREENSHOT_H_

#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "src/clipboard.h"
#include "src/frame_grabber.h"
#include "src/screenshot.h"

namespace desktop_screen_recorder {
namespace test {

// A |width| x |height| image of one BGRA color.
inline BgraImage SolidImage(uint32_t width, uint32_t height, uint8_t b, uint8_t g, uint8_t r) {
  BgraImage image{width, height, std::vector<uint8_t>(size_t{width} * height * 4)};
  for (size_t i = 0; i < image.pixels.size(); i += 4) {
    image.pixels[i] = b;
    image.pixels[i + 1] = g;
    image.pixels[i + 2] = r;
    image.pixels[i + 3] = 255;
  }
  return image;
}

struct GrabCall {
  CaptureTarget target;
  bool show_cursor;
  VideoResolution resolution;
};

// Returns |image|, or throws |error| if set. Records every call in |calls|.
class FakeFrameGrabber final : public IFrameGrabber {
 public:
  struct Control {
    BgraImage image = SolidImage(4, 2, 10, 20, 30);
    std::optional<RecorderError> error;
    std::vector<GrabCall> calls;
  };

  explicit FakeFrameGrabber(std::shared_ptr<Control> control) : control_(std::move(control)) {}

  BgraImage Grab(const CaptureTarget& target, bool show_cursor,
                 VideoResolution resolution) override {
    control_->calls.push_back({target, show_cursor, resolution});
    if (control_->error) throw RecorderErrorException(*control_->error);
    return control_->image;
  }

 private:
  std::shared_ptr<Control> control_;
};

// Keeps the images it is given.
class FakeClipboard final : public IClipboard {
 public:
  explicit FakeClipboard(std::shared_ptr<std::vector<BgraImage>> images)
      : images_(std::move(images)) {}

  void SetImage(const BgraImage& image) override { images_->push_back(image); }

 private:
  std::shared_ptr<std::vector<BgraImage>> images_;
};

// Records requests and returns |result| or throws |error|. Thread-safe: the
// plugin calls it from the controller's session thread.
class FakeScreenshotTaker final : public IScreenshotTaker {
 public:
  ScreenshotResult Take(const ScreenshotRequest& request) override {
    std::lock_guard lock(mutex_);
    requests_.push_back(request);
    if (error) throw RecorderErrorException(*error);
    return result;
  }

  std::vector<ScreenshotRequest> requests() {
    std::lock_guard lock(mutex_);
    return requests_;
  }

  ScreenshotResult result{std::nullopt, 640, 480};
  std::optional<RecorderError> error;

 private:
  std::mutex mutex_;
  std::vector<ScreenshotRequest> requests_;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_SCREENSHOT_H_
