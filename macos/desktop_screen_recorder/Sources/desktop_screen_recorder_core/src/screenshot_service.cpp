#include "screenshot_service.h"

#include <utility>
#include <variant>

#include "output_file.h"

namespace desktop_screen_recorder {

ScreenshotService::ScreenshotService(std::unique_ptr<IFrameGrabber> grabber,
                                     std::shared_ptr<IClipboard> clipboard,
                                     EncoderFactory encoders)
    : grabber_(std::move(grabber)),
      clipboard_(std::move(clipboard)),
      encoders_(std::move(encoders)) {}

ScreenshotResult ScreenshotService::Take(const ScreenshotRequest& request) {
  const BgraImage image = grabber_->Grab(request.source, request.show_cursor, request.resolution);
  if (const auto* file = std::get_if<FileDestination>(&request.destination)) {
    WriteFile(file->path, encoders_(request.format)->Encode(image, request.quality));
    return {file->path, image.width, image.height};
  }
  clipboard_->SetImage(image);
  return {std::nullopt, image.width, image.height};
}

}  // namespace desktop_screen_recorder
