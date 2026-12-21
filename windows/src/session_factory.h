#ifndef DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
#define DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>
#include <winrt/Windows.Graphics.Capture.h>

#include <memory>

#include "recording_session_interface.h"

namespace desktop_screen_recorder {

// Creates sessions that record the primary monitor with Windows Graphics
// Capture into an H.264/MP4 file via Media Foundation.
//
// The D3D device and the capture item are reused across sessions: a new
// device per recording piled up memory that D3D frees lazily, and every new
// capture item permanently costs OS handles. Not thread-safe; the
// RecorderController calls it from its single executor thread.
class PrimaryMonitorSessionFactory {
 public:
  // Throws RecorderErrorException.
  std::unique_ptr<IRecordingSession> Create();

 private:
  winrt::com_ptr<ID3D11Device> Device();
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem Item();

  winrt::com_ptr<ID3D11Device> device_;
  HMONITOR monitor_ = nullptr;
  winrt::Windows::Graphics::Capture::GraphicsCaptureItem item_{nullptr};
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_SESSION_FACTORY_H_
