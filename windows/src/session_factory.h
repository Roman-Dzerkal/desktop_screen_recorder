#ifndef DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>
#include <winrt/Windows.Graphics.Capture.h>

#include <map>
#include <memory>
#include <string>

#include "frame_processor.h"
#include "monitor_provider.h"
#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates sessions that record a monitor with Windows Graphics Capture into
// an H.264/MP4 file via Media Foundation.
//
// The D3D device and the capture items are reused across sessions: a new
// device per recording piled up memory that D3D frees lazily, and every new
// capture item permanently costs OS handles. Not thread-safe; the
// RecorderController calls it from its single executor thread.
class MonitorSessionFactory {
 public:
  explicit MonitorSessionFactory(std::shared_ptr<const IMonitorProvider> monitors);

  // Records the monitor named by |options.monitor_id| (primary if empty).
  // Throws RecorderErrorException, e.g. kMonitorNotFound.
  std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options);

 private:
  struct CachedItem {
    HMONITOR monitor;
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem item;
  };

  // Scales the capture down to |options.resolution|, or passes it through.
  static std::unique_ptr<IFrameProcessor> CreateProcessor(winrt::com_ptr<ID3D11Device> device,
                                                          VideoSize capture,
                                                          const RecordingOptions& options);
  winrt::com_ptr<ID3D11Device> Device();
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem Item(const MonitorInfo& monitor);

  std::shared_ptr<const IMonitorProvider> monitors_;
  winrt::com_ptr<ID3D11Device> device_;
  std::map<std::wstring, CachedItem> items_;  // By MonitorInfo::id.
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
