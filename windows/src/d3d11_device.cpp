#include "d3d11_device.h"

#include <d3d11_4.h>
#include <dxgi.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

HRESULT TryCreateDevice(D3D_DRIVER_TYPE type, ID3D11Device** device) {
  const UINT flags =
      D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
  return D3D11CreateDevice(nullptr, type, nullptr, flags, nullptr, 0,
                           D3D11_SDK_VERSION, device, nullptr, nullptr);
}

}  // namespace

winrt::com_ptr<ID3D11Device> CreateD3D11Device() {
  winrt::com_ptr<ID3D11Device> device;
  HRESULT hr = TryCreateDevice(D3D_DRIVER_TYPE_HARDWARE, device.put());
  if (hr == DXGI_ERROR_UNSUPPORTED) {
    hr = TryCreateDevice(D3D_DRIVER_TYPE_WARP, device.put());
  }
  if (FAILED(hr)) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "Failed to create a Direct3D 11 device.", hr);
  }
  // The device is used from the capture and encoder threads.
  if (auto multithread = device.try_as<ID3D11Multithread>()) {
    multithread->SetMultithreadProtected(TRUE);
  }
  return device;
}

winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice
CreateWinrtDevice(ID3D11Device* device) {
  winrt::com_ptr<IDXGIDevice> dxgi_device;
  winrt::com_ptr<::IInspectable> inspectable;
  HRESULT hr = device->QueryInterface(IID_PPV_ARGS(dxgi_device.put()));
  if (SUCCEEDED(hr)) {
    hr = CreateDirect3D11DeviceFromDXGIDevice(dxgi_device.get(),
                                              inspectable.put());
  }
  if (FAILED(hr)) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "Failed to wrap the Direct3D 11 device.", hr);
  }
  return inspectable.as<
      winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();
}

}  // namespace desktop_screen_recorder
