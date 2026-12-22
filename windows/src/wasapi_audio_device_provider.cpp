#include "wasapi_audio_device_provider.h"

#include <windows.h>
#include <unknwn.h>
#include <mmdeviceapi.h>
#include <propsys.h>

#include <winrt/base.h>

#include <algorithm>

namespace desktop_screen_recorder {

namespace {

// PKEY_Device_FriendlyName, declared here so that this file does not depend
// on the include order and INITGUID that functiondiscoverykeys_devpkey.h needs.
constexpr PROPERTYKEY kFriendlyName = {
    {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

std::wstring DeviceId(IMMDevice* device) {
  LPWSTR id = nullptr;
  if (FAILED(device->GetId(&id))) return {};
  std::wstring result(id);
  CoTaskMemFree(id);
  return result;
}

std::wstring FriendlyName(IMMDevice* device) {
  winrt::com_ptr<IPropertyStore> properties;
  if (FAILED(device->OpenPropertyStore(STGM_READ, properties.put()))) return {};
  PROPVARIANT value;
  PropVariantInit(&value);
  std::wstring name;
  if (SUCCEEDED(properties->GetValue(kFriendlyName, &value)) &&
      value.vt == VT_LPWSTR) {
    name = value.pwszVal;
  }
  PropVariantClear(&value);
  return name;
}

}  // namespace

std::vector<AudioDeviceInfo> WasapiAudioDeviceProvider::List() const {
  std::vector<AudioDeviceInfo> devices;
  winrt::com_ptr<IMMDeviceEnumerator> enumerator;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(enumerator.put())))) {
    return devices;
  }
  std::wstring default_id;
  winrt::com_ptr<IMMDevice> default_device;
  if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, default_device.put()))) {
    default_id = DeviceId(default_device.get());
  }
  winrt::com_ptr<IMMDeviceCollection> collection;
  UINT count = 0;
  if (FAILED(enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, collection.put())) ||
      FAILED(collection->GetCount(&count))) {
    return devices;
  }
  for (UINT i = 0; i < count; ++i) {
    winrt::com_ptr<IMMDevice> device;
    if (FAILED(collection->Item(i, device.put()))) continue;
    std::wstring id = DeviceId(device.get());
    if (id.empty()) continue;
    const bool is_default = id == default_id;
    devices.push_back({std::move(id), FriendlyName(device.get()), is_default});
  }
  std::stable_partition(devices.begin(), devices.end(),
                        [](const AudioDeviceInfo& device) { return device.is_default; });
  return devices;
}

}  // namespace desktop_screen_recorder
