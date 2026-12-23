#ifndef DESKTOP_SCREEN_RECORDER_CAPTURE_PLANNER_H_
#define DESKTOP_SCREEN_RECORDER_CAPTURE_PLANNER_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>
#include <winrt/Windows.Graphics.Capture.h>

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "capture_source.h"
#include "capture_target.h"
#include "frame_processor.h"
#include "monitor_provider.h"
#include "resolution_policy.h"
#include "wgc_capture.h"

namespace desktop_screen_recorder {

// The capture source for a target and the part of its frames to keep.
struct CapturePlan {
  std::unique_ptr<ICaptureSource> capture;
  std::optional<FrameRect> crop;  // Whole frame if empty.
  // The content can change size (a window), so frames are always fitted
  // into the output size.
  bool resizable = false;
};

// Turns a capture target (a monitor, a window or a region of a monitor) into
// a Windows Graphics Capture source. Shared by recordings and screenshots.
//
// The D3D device and the capture items are reused: a new device per capture
// piled up memory that D3D frees lazily, and every new capture item
// permanently costs OS handles. Not thread-safe; it is used from the
// RecorderController's single executor thread.
class CapturePlanner {
 public:
  explicit CapturePlanner(std::shared_ptr<const IMonitorProvider> monitors);

  // The shared device, recreated after a GPU reset or driver update.
  winrt::com_ptr<ID3D11Device> Device();

  // A capture of |target| that renders into Device(). Throws
  // RecorderErrorException, e.g. kMonitorNotFound, kWindowNotFound or
  // kInvalidRegion.
  CapturePlan Plan(const CaptureTarget& target, const CaptureOptions& options);

 private:
  struct CachedItem {
    HMONITOR monitor;
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem item;
  };

  CapturePlan Plan(const MonitorTarget& target, const CaptureOptions& options);
  CapturePlan Plan(const WindowTarget& target, const CaptureOptions& options);
  CapturePlan Plan(const RegionTarget& target, const CaptureOptions& options);
  CapturePlan Plan(const SystemPickerTarget& target, const CaptureOptions& options);

  winrt::Windows::Graphics::Capture::GraphicsCaptureItem Item(const MonitorInfo& monitor);
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem Item(HWND window);

  std::shared_ptr<const IMonitorProvider> monitors_;
  winrt::com_ptr<ID3D11Device> device_;
  std::map<std::wstring, CachedItem> items_;  // By MonitorInfo::id.
  // Capturing the same window again reuses its item. Entries of windows
  // that no longer exist are dropped on the next window capture.
  std::map<HWND, winrt::Windows::Graphics::Capture::GraphicsCaptureItem> window_items_;
};

// Crops to |plan.crop|, scales down to |resolution| and converts to |format|,
// or passes BGRA frames through when nothing changes them and the content
// cannot be resized.
std::unique_ptr<IFrameProcessor> CreateFrameProcessor(winrt::com_ptr<ID3D11Device> device,
                                                      const CapturePlan& plan,
                                                      VideoResolution resolution,
                                                      PixelFormat format = PixelFormat::kBgra);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPTURE_PLANNER_H_
