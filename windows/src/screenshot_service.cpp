#include "screenshot_service.h"

#include <windows.h>

#include <variant>
#include <vector>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// Writes |bytes| to |path|, replacing an existing file.
void WriteFileBytes(const std::wstring& path, const std::vector<uint8_t>& bytes) {
  HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    throw RecorderErrorException(ErrorCode::kFileAccessDenied, "Cannot create the image file.",
                                 HRESULT_FROM_WIN32(GetLastError()));
  }
  DWORD written = 0;
  const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
  const DWORD error = GetLastError();
  CloseHandle(file);
  if (!ok || written != bytes.size()) {
    DeleteFileW(path.c_str());
    throw RecorderErrorException(ErrorCode::kFileAccessDenied, "Cannot write the image file.",
                                 HRESULT_FROM_WIN32(error));
  }
}

}  // namespace

ScreenshotService::ScreenshotService(std::unique_ptr<IFrameGrabber> grabber,
                                     std::unique_ptr<IClipboard> clipboard,
                                     EncoderFactory encoders)
    : grabber_(std::move(grabber)),
      clipboard_(std::move(clipboard)),
      encoders_(std::move(encoders)) {}

ScreenshotResult ScreenshotService::Take(const ScreenshotRequest& request) {
  const BgraImage image = grabber_->Grab(request.source, request.show_cursor, request.resolution);
  if (const auto* file = std::get_if<FileDestination>(&request.destination)) {
    WriteFileBytes(file->path, encoders_(request.format)->Encode(image, request.quality));
    return {file->path, image.width, image.height};
  }
  clipboard_->SetImage(image);
  return {std::nullopt, image.width, image.height};
}

}  // namespace desktop_screen_recorder
