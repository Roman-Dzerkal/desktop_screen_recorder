#ifndef DESKTOP_SCREEN_RECORDER_D3D11_DEVICE_H_
#define DESKTOP_SCREEN_RECORDER_D3D11_DEVICE_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>

#include <winrt/base.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

namespace desktop_screen_recorder {

// Creates a hardware D3D11 device with BGRA and video support, falling back
// to WARP. Throws RecorderErrorException(kCaptureUnavailable) on failure.
winrt::com_ptr<ID3D11Device> CreateD3D11Device();

// Wraps a D3D11 device for use with WinRT APIs (Windows Graphics Capture).
winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice
CreateWinrtDevice(ID3D11Device* device);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_D3D11_DEVICE_H_
