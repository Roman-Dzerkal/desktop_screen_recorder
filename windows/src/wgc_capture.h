#ifndef DESKTOP_SCREEN_RECORDER_WGC_CAPTURE_H_
#define DESKTOP_SCREEN_RECORDER_WGC_CAPTURE_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <memory>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "capture_source.h"

namespace desktop_screen_recorder {

// How Windows Graphics Capture renders the captured content. Options the OS
// does not support are ignored.
struct CaptureOptions {
  // Draw the mouse cursor into the frames (Windows 10 2004+).
  bool show_cursor = true;
  // Let Windows draw the yellow border around the captured monitor. Hiding
  // it needs Windows 11 and is skipped if the OS denies borderless capture.
  bool show_border = true;
};

// Captures a monitor or a window with Windows Graphics Capture (Windows 10
// 1903+). When a captured window is resized, the frame pool follows its
// size, so frames always hold the whole window.
class WgcCapture final : public ICaptureSource {
 public:
  // Whether Windows Graphics Capture is available on this system.
  static bool IsSupported();

  static HMONITOR PrimaryMonitor();

  // Creates the capture item for |monitor|. Each item costs a couple of OS
  // handles that Windows does not give back, so reuse items across captures.
  // Throws RecorderErrorException on failure.
  static winrt::Windows::Graphics::Capture::GraphicsCaptureItem
  CreateItemForMonitor(HMONITOR monitor);

  // Creates the capture item for a top-level window. Throws
  // RecorderErrorException(kWindowNotFound) if the window does not exist or
  // cannot be captured.
  static winrt::Windows::Graphics::Capture::GraphicsCaptureItem
  CreateItemForWindow(HWND window);

  // Creates a capture of |item| that renders into |device|. Pass the
  // |window| an item was created for: WGC does not always raise Closed for a
  // destroyed window, so the capture also checks that it still exists.
  static std::unique_ptr<WgcCapture> ForItem(
      winrt::com_ptr<ID3D11Device> device,
      winrt::Windows::Graphics::Capture::GraphicsCaptureItem item,
      CaptureOptions options = {}, HWND window = nullptr);

  // Convenience for tests: a new item for the primary monitor.
  // Throws RecorderErrorException on failure.
  static std::unique_ptr<WgcCapture> ForPrimaryMonitor(
      winrt::com_ptr<ID3D11Device> device);

  ~WgcCapture() override;

  WgcCapture(const WgcCapture&) = delete;
  WgcCapture& operator=(const WgcCapture&) = delete;

  uint32_t width() const override;
  uint32_t height() const override;
  void Start(FrameHandler on_frame, ErrorHandler on_error, ClosedHandler on_closed) override;
  void Stop() override;

 private:
  WgcCapture(winrt::com_ptr<ID3D11Device> device,
             winrt::Windows::Graphics::Capture::GraphicsCaptureItem item,
             CaptureOptions options, HWND window);

  // Polls |window_| until it is gone or the capture stops.
  void WatchWindow();
  void ReportClosed();

  // Applies |options_| to |session_| before capture starts.
  void ApplyOptions();

  void OnFrameArrived(
      const winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool& pool,
      const winrt::Windows::Foundation::IInspectable&);
  void OnItemClosed(
      const winrt::Windows::Graphics::Capture::GraphicsCaptureItem&,
      const winrt::Windows::Foundation::IInspectable&);
  void ReportError(const RecorderError& error);

  winrt::com_ptr<ID3D11Device> device_;
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem item_;
  CaptureOptions options_;
  HWND window_;  // Null for a monitor.
  winrt::Windows::Graphics::SizeInt32 size_;
  // Current size of the frame pool buffers. Touched only by Start() and the
  // frame callback, which do not run at the same time.
  winrt::Windows::Graphics::SizeInt32 pool_size_{};
  winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice winrt_device_{nullptr};

  winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool pool_{nullptr};
  winrt::Windows::Graphics::Capture::GraphicsCaptureSession session_{nullptr};
  winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool::FrameArrived_revoker frame_arrived_;
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem::Closed_revoker item_closed_;

  // Guards |running_| and handler invocation so Stop() can wait for an
  // in-flight callback to finish.
  std::mutex callback_mutex_;
  bool running_ = false;
  FrameHandler on_frame_;
  ErrorHandler on_error_;
  ClosedHandler on_closed_;

  std::thread watcher_;
  std::mutex watcher_mutex_;
  std::condition_variable watcher_wake_;
  bool watcher_stop_ = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_WGC_CAPTURE_H_
