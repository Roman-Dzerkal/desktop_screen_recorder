#ifndef DESKTOP_SCREEN_RECORDER_TEST_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_TEST_UTILS_H_

#include <windows.h>
#include <unknwn.h>
#include <d3d11.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <winrt/base.h>

#include <cstdint>
#include <string>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

// Unique path in the temp directory; the file is deleted on destruction.
class TempFile {
 public:
  explicit TempFile(const wchar_t* name) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    path_ = std::wstring(dir) + L"dsr_test_" + std::to_wstring(GetCurrentProcessId()) +
            L"_" + name;
    DeleteFileW(path_.c_str());
  }
  ~TempFile() { DeleteFileW(path_.c_str()); }
  const std::wstring& path() const { return path_; }

 private:
  std::wstring path_;
};

struct Mp4Info {
  GUID subtype{};
  uint32_t width = 0;
  uint32_t height = 0;
  int64_t duration_hns = 0;
  int frames = 0;
};

// Reads an MP4 back with Media Foundation. Returns false if it cannot be read.
inline bool InspectMp4(const std::wstring& path, Mp4Info* info) {
  if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return false;
  bool ok = false;
  {
    winrt::com_ptr<IMFSourceReader> reader;
    if (SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, reader.put()))) {
      PROPVARIANT duration;
      PropVariantInit(&duration);
      winrt::com_ptr<IMFMediaType> type;
      if (SUCCEEDED(reader->GetPresentationAttribute(
              static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION,
              &duration)) &&
          SUCCEEDED(reader->GetNativeMediaType(
              static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0,
              type.put()))) {
        info->duration_hns = static_cast<int64_t>(duration.uhVal.QuadPart);
        type->GetGUID(MF_MT_SUBTYPE, &info->subtype);
        UINT32 width = 0, height = 0;
        MFGetAttributeSize(type.get(), MF_MT_FRAME_SIZE, &width, &height);
        info->width = width;
        info->height = height;

        while (true) {
          DWORD flags = 0;
          LONGLONG timestamp = 0;
          winrt::com_ptr<IMFSample> sample;
          if (FAILED(reader->ReadSample(
                  static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0,
                  nullptr, &flags, &timestamp, sample.put()))) {
            break;
          }
          if (sample) ++info->frames;
          if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            ok = true;
            break;
          }
        }
      }
      PropVariantClear(&duration);
    }
  }
  MFShutdown();
  return ok;
}

// A BGRA texture filled with one color (0xAARRGGBB).
inline winrt::com_ptr<ID3D11Texture2D> CreateSolidTexture(ID3D11Device* device,
                                                          uint32_t width,
                                                          uint32_t height,
                                                          uint32_t color) {
  std::vector<uint32_t> pixels(static_cast<size_t>(width) * height, color);
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  const D3D11_SUBRESOURCE_DATA data{pixels.data(), width * 4, 0};
  winrt::com_ptr<ID3D11Texture2D> texture;
  winrt::check_hresult(device->CreateTexture2D(&desc, &data, texture.put()));
  return texture;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_TEST_UTILS_H_
