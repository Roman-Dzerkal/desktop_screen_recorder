#include "win32_clipboard.h"

#include <windows.h>

#include <cstring>
#include <utility>
#include <vector>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// Movable global memory of |size| bytes; freed unless
// released to the clipboard.
class GlobalBuffer {
 public:
  explicit GlobalBuffer(size_t size) : handle_(GlobalAlloc(GMEM_MOVEABLE, size)) {
    if (!handle_) {
      throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                   "Out of memory for the clipboard image.");
    }
  }
  ~GlobalBuffer() {
    if (handle_) GlobalFree(handle_);
  }
  GlobalBuffer(const GlobalBuffer&) = delete;
  GlobalBuffer& operator=(const GlobalBuffer&) = delete;

  uint8_t* Lock() { return static_cast<uint8_t*>(GlobalLock(handle_)); }
  void Unlock() { GlobalUnlock(handle_); }
  HGLOBAL get() const { return handle_; }
  HGLOBAL Release() { return std::exchange(handle_, nullptr); }

 private:
  HGLOBAL handle_;
};

std::unique_ptr<GlobalBuffer> MakeDib(const BgraImage& image) {
  BITMAPINFOHEADER header{};
  header.biSize = sizeof(header);
  header.biWidth = static_cast<LONG>(image.width);
  header.biHeight = static_cast<LONG>(image.height);  // Positive: bottom-up rows.
  header.biPlanes = 1;
  header.biBitCount = 32;
  header.biCompression = BI_RGB;
  header.biSizeImage = static_cast<DWORD>(image.pixels.size());
  auto buffer = std::make_unique<GlobalBuffer>(sizeof(header) + image.pixels.size());
  uint8_t* data = buffer->Lock();
  std::memcpy(data, &header, sizeof(header));
  uint8_t* pixels = data + sizeof(header);
  for (uint32_t y = 0; y < image.height; ++y) {
    std::memcpy(pixels + size_t{image.height - 1 - y} * image.stride(),
                image.pixels.data() + size_t{y} * image.stride(), image.stride());
  }
  buffer->Unlock();
  return buffer;
}

std::unique_ptr<GlobalBuffer> MakeBytes(const std::vector<uint8_t>& bytes) {
  auto buffer = std::make_unique<GlobalBuffer>(bytes.size());
  std::memcpy(buffer->Lock(), bytes.data(), bytes.size());
  buffer->Unlock();
  return buffer;
}

// A hidden message-only window that owns the clipboard while it is open:
// with no owner, SetClipboardData fails after EmptyClipboard.
class OwnerWindow {
 public:
  OwnerWindow()
      : window_(CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                GetModuleHandleW(nullptr), nullptr)) {}
  ~OwnerWindow() {
    if (window_) DestroyWindow(window_);
  }
  OwnerWindow(const OwnerWindow&) = delete;
  OwnerWindow& operator=(const OwnerWindow&) = delete;
  HWND get() const { return window_; }

 private:
  HWND window_;
};

}  // namespace

Win32Clipboard::Win32Clipboard(std::unique_ptr<IImageEncoder> png) : png_(std::move(png)) {}

void Win32Clipboard::SetImage(const BgraImage& image) {
  auto png = MakeBytes(png_->Encode(image, 100));
  auto dib = MakeDib(image);
  static const UINT png_format = RegisterClipboardFormatW(L"PNG");

  OwnerWindow owner;
  // Another app may hold the clipboard for a moment.
  bool opened = false;
  for (int attempt = 0; attempt < 20 && !opened; ++attempt) {
    opened = OpenClipboard(owner.get()) != FALSE;
    if (!opened) Sleep(25);
  }
  if (!opened) {
    throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                 "The clipboard is in use by another application.",
                                 HRESULT_FROM_WIN32(GetLastError()));
  }
  // The clipboard owns the memory once SetClipboardData succeeds.
  auto put = [](UINT format, GlobalBuffer& buffer) {
    if (!SetClipboardData(format, buffer.get())) return false;
    buffer.Release();
    return true;
  };
  const bool ok = EmptyClipboard() && put(png_format, *png) && put(CF_DIB, *dib);
  const DWORD last_error = GetLastError();
  CloseClipboard();
  if (!ok) {
    throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                 "Could not put the image on the clipboard.",
                                 HRESULT_FROM_WIN32(last_error));
  }
}

}  // namespace desktop_screen_recorder
