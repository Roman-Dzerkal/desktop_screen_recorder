#include "capture_access.h"

#include <windows.h>
#include <unknwn.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Security.Authorization.AppCapabilityAccess.h>

namespace desktop_screen_recorder {

bool IsBorderlessCaptureAllowed() {
  static const bool allowed = [] {
    namespace wgc = winrt::Windows::Graphics::Capture;
    using winrt::Windows::Foundation::Metadata::ApiInformation;
    using winrt::Windows::Security::Authorization::AppCapabilityAccess::
        AppCapabilityAccessStatus;
    try {
      if (!ApiInformation::IsPropertyPresent(
              L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsBorderRequired")) {
        return false;
      }
      return wgc::GraphicsCaptureAccess::RequestAccessAsync(
                 wgc::GraphicsCaptureAccessKind::Borderless)
                 .get() == AppCapabilityAccessStatus::Allowed;
    } catch (const winrt::hresult_error&) {
      return false;
    }
  }();
  return allowed;
}

}  // namespace desktop_screen_recorder
