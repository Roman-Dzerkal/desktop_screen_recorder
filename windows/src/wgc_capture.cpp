#include "wgc_capture.h"

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <utility>

#include <winrt/Windows.Foundation.Metadata.h>

#include "capture_access.h"
#include "d3d11_device.h"

namespace desktop_screen_recorder {

namespace wgc = winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;

namespace {

// Two buffers let WGC render the next frame while we consume the current one.
constexpr int32_t kFramePoolBuffers = 2;

}  // namespace

bool WgcCapture::IsSupported() {
  try {
    return wgc::GraphicsCaptureSession::IsSupported();
  } catch (const winrt::hresult_error&) {
    return false;  // The WinRT class is missing on old Windows versions.
  }
}

HMONITOR WgcCapture::PrimaryMonitor() {
  return MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

std::unique_ptr<WgcCapture> WgcCapture::ForPrimaryMonitor(
    winrt::com_ptr<ID3D11Device> device) {
  return ForItem(std::move(device), CreateItemForMonitor(PrimaryMonitor()));
}

std::unique_ptr<WgcCapture> WgcCapture::ForItem(
    winrt::com_ptr<ID3D11Device> device, wgc::GraphicsCaptureItem item,
    CaptureOptions options, HWND window) {
  return std::unique_ptr<WgcCapture>(
      new WgcCapture(std::move(device), std::move(item), options, window));
}

wgc::GraphicsCaptureItem WgcCapture::CreateItemForMonitor(HMONITOR monitor) {
  if (!IsSupported()) {
    throw RecorderErrorException(
        ErrorCode::kUnsupportedPlatform,
        "Windows Graphics Capture requires Windows 10 version 1903 or later.");
  }

  wgc::GraphicsCaptureItem item{nullptr};
  HRESULT hr = E_FAIL;
  try {
    auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem,
                                                 IGraphicsCaptureItemInterop>();
    hr = interop->CreateForMonitor(monitor,
                                   winrt::guid_of<wgc::GraphicsCaptureItem>(),
                                   winrt::put_abi(item));
  } catch (const winrt::hresult_error& e) {
    hr = e.code();
  }
  if (FAILED(hr) || !item) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "Failed to create a capture item for the "
                                 "monitor.",
                                 hr);
  }
  return item;
}

wgc::GraphicsCaptureItem WgcCapture::CreateItemForWindow(HWND window) {
  if (!IsSupported()) {
    throw RecorderErrorException(
        ErrorCode::kUnsupportedPlatform,
        "Windows Graphics Capture requires Windows 10 version 1903 or later.");
  }
  if (!window || !IsWindow(window)) {
    throw RecorderErrorException(ErrorCode::kWindowNotFound, "The window does not exist.");
  }
  wgc::GraphicsCaptureItem item{nullptr};
  HRESULT hr = E_FAIL;
  try {
    auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem,
                                                 IGraphicsCaptureItemInterop>();
    hr = interop->CreateForWindow(window, winrt::guid_of<wgc::GraphicsCaptureItem>(),
                                  winrt::put_abi(item));
  } catch (const winrt::hresult_error& e) {
    hr = e.code();
  }
  if (FAILED(hr) || !item) {
    // Child windows, invisible and some system windows cannot be captured.
    throw RecorderErrorException(ErrorCode::kWindowNotFound,
                                 "The window cannot be captured.", hr);
  }
  return item;
}

WgcCapture::WgcCapture(winrt::com_ptr<ID3D11Device> device,
                       wgc::GraphicsCaptureItem item, CaptureOptions options, HWND window)
    : device_(std::move(device)),
      item_(std::move(item)),
      options_(options),
      window_(window),
      size_(item_.Size()) {}

WgcCapture::~WgcCapture() { Stop(); }

uint32_t WgcCapture::width() const { return static_cast<uint32_t>(size_.Width); }

uint32_t WgcCapture::height() const {
  return static_cast<uint32_t>(size_.Height);
}

void WgcCapture::Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) {
  {
    std::lock_guard lock(callback_mutex_);
    on_frame_ = std::move(on_frame);
    on_error_ = std::move(on_error);
    on_closed_ = std::move(on_closed);
    running_ = true;
  }
  try {
    // Free-threaded: frames arrive on a worker thread, not the Flutter UI
    // thread, and do not need a dispatcher queue.
    winrt_device_ = CreateWinrtDevice(device_.get());
    pool_size_ = size_;
    pool_ = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(
        winrt_device_, DirectXPixelFormat::B8G8R8A8UIntNormalized, kFramePoolBuffers, pool_size_);
    frame_arrived_ = pool_.FrameArrived(winrt::auto_revoke,
                                        {this, &WgcCapture::OnFrameArrived});
    item_closed_ =
        item_.Closed(winrt::auto_revoke, {this, &WgcCapture::OnItemClosed});
    session_ = pool_.CreateCaptureSession(item_);
    ApplyOptions();
    session_.StartCapture();
    if (window_) {
      watcher_stop_ = false;
      watcher_ = std::thread(&WgcCapture::WatchWindow, this);
    }
  } catch (const winrt::hresult_error& e) {
    Stop();
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "Failed to start screen capture: " +
                                     winrt::to_string(e.message()),
                                 e.code());
  }
}

void WgcCapture::ApplyOptions() {
  using winrt::Windows::Foundation::Metadata::ApiInformation;
  constexpr wchar_t kSessionClass[] = L"Windows.Graphics.Capture.GraphicsCaptureSession";

  // Both are cosmetic, so a failure keeps the OS default instead of failing
  // the recording.
  try {
    if (ApiInformation::IsPropertyPresent(kSessionClass, L"IsCursorCaptureEnabled")) {
      session_.IsCursorCaptureEnabled(options_.show_cursor);
    }
  } catch (const winrt::hresult_error&) {
  }
  try {
    if (!options_.show_border && IsBorderlessCaptureAllowed()) {
      session_.IsBorderRequired(false);
    }
  } catch (const winrt::hresult_error&) {
  }
}

void WgcCapture::Stop() {
  if (watcher_.joinable()) {
    {
      std::lock_guard lock(watcher_mutex_);
      watcher_stop_ = true;
    }
    watcher_wake_.notify_all();
    watcher_.join();
  }
  {
    // Waits for an in-flight handler; none runs after this block.
    std::lock_guard lock(callback_mutex_);
    running_ = false;
    on_frame_ = nullptr;
    on_error_ = nullptr;
    on_closed_ = nullptr;
  }
  frame_arrived_.revoke();
  item_closed_.revoke();
  if (session_) {
    session_.Close();
    session_ = nullptr;
  }
  if (pool_) {
    pool_.Close();
    pool_ = nullptr;
  }
}

void WgcCapture::OnFrameArrived(const wgc::Direct3D11CaptureFramePool& pool,
                                const winrt::Windows::Foundation::IInspectable&) {
  try {
    wgc::Direct3D11CaptureFrame frame = pool.TryGetNextFrame();
    if (!frame) return;

    auto access = frame.Surface().as<
        ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(
        access->GetInterface(IID_PPV_ARGS(texture.put())));

    const auto content = frame.ContentSize();
    CapturedFrame captured{texture.get(), frame.SystemRelativeTime().count(),
                           static_cast<uint32_t>(content.Width),
                           static_cast<uint32_t>(content.Height)};

    {
      std::lock_guard lock(callback_mutex_);
      if (running_ && on_frame_) on_frame_(captured);
    }

    // A resized window: new frames should have its new size. Recreating the
    // pool from its own callback is the documented pattern.
    if (content.Width > 0 && content.Height > 0 &&
        (content.Width != pool_size_.Width || content.Height != pool_size_.Height)) {
      pool_size_ = content;
      pool.Recreate(winrt_device_, DirectXPixelFormat::B8G8R8A8UIntNormalized,
                    kFramePoolBuffers, pool_size_);
    }
  } catch (const winrt::hresult_error& e) {
    ReportError({ErrorCode::kRecordingFailed,
                 "Failed to read a captured frame: " +
                     winrt::to_string(e.message()),
                 e.code()});
  }
}

void WgcCapture::OnItemClosed(const wgc::GraphicsCaptureItem&,
                              const winrt::Windows::Foundation::IInspectable&) {
  ReportClosed();
}

void WgcCapture::WatchWindow() {
  std::unique_lock lock(watcher_mutex_);
  while (!watcher_wake_.wait_for(lock, std::chrono::milliseconds(100),
                                 [this] { return watcher_stop_; })) {
    if (!IsWindow(window_)) {
      lock.unlock();
      ReportClosed();
      return;
    }
  }
}

void WgcCapture::ReportClosed() {
  std::lock_guard lock(callback_mutex_);
  if (!running_) return;
  if (on_closed_) {
    // Once only, and no frames after it.
    running_ = false;
    on_closed_();
  } else if (on_error_) {
    on_error_({ErrorCode::kCaptureUnavailable,
               "The captured monitor or window is no longer available.", std::nullopt});
  }
}

void WgcCapture::ReportError(const RecorderError& error) {
  std::lock_guard lock(callback_mutex_);
  if (running_ && on_error_) on_error_(error);
}

}  // namespace desktop_screen_recorder
