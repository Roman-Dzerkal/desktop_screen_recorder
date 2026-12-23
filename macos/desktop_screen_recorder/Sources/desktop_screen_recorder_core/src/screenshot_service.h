#ifndef DESKTOP_SCREEN_RECORDER_SCREENSHOT_SERVICE_H_
#define DESKTOP_SCREEN_RECORDER_SCREENSHOT_SERVICE_H_

#include <functional>
#include <memory>

#include "clipboard.h"
#include "frame_grabber.h"
#include "image_encoder.h"
#include "screenshot.h"

namespace desktop_screen_recorder {

// Takes a screenshot: grabs a frame, then writes it to a file in the
// requested format or puts it on the clipboard. The same as the Linux one.
class ScreenshotService final : public IScreenshotTaker {
 public:
  using EncoderFactory = std::function<std::unique_ptr<IImageEncoder>(ImageFormat format)>;

  ScreenshotService(std::unique_ptr<IFrameGrabber> grabber, std::shared_ptr<IClipboard> clipboard,
                    EncoderFactory encoders = CreateImageEncoder);

  // A file that cannot be written fails with kFileAccessDenied.
  ScreenshotResult Take(const ScreenshotRequest& request) override;

 private:
  const std::unique_ptr<IFrameGrabber> grabber_;
  const std::shared_ptr<IClipboard> clipboard_;
  const EncoderFactory encoders_;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SCREENSHOT_SERVICE_H_
