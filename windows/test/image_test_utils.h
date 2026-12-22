#ifndef DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_

#include <windows.h>
#include <unknwn.h>
#include <wincodec.h>

#include <winrt/base.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "src/bgra_image.h"

namespace desktop_screen_recorder {
namespace test {

// Decodes PNG or JPEG bytes with WIC into 32-bit BGRA.
inline BgraImage DecodeWithWic(const std::vector<uint8_t>& bytes) {
  auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
  winrt::com_ptr<IWICStream> stream;
  winrt::check_hresult(factory->CreateStream(stream.put()));
  winrt::check_hresult(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()),
                                                    static_cast<DWORD>(bytes.size())));
  winrt::com_ptr<IWICBitmapDecoder> decoder;
  winrt::check_hresult(factory->CreateDecoderFromStream(
      stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
  winrt::com_ptr<IWICBitmapFrameDecode> frame;
  winrt::check_hresult(decoder->GetFrame(0, frame.put()));
  winrt::com_ptr<IWICFormatConverter> converter;
  winrt::check_hresult(factory->CreateFormatConverter(converter.put()));
  winrt::check_hresult(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppBGRA,
                                             WICBitmapDitherTypeNone, nullptr, 0,
                                             WICBitmapPaletteTypeCustom));
  BgraImage image;
  winrt::check_hresult(converter->GetSize(&image.width, &image.height));
  image.pixels.resize(size_t{image.width} * image.height * 4);
  winrt::check_hresult(converter->CopyPixels(nullptr, image.stride(),
                                             static_cast<UINT>(image.pixels.size()),
                                             image.pixels.data()));
  return image;
}

inline std::vector<uint8_t> ReadFileBytes(const std::wstring& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

inline bool StartsWith(const std::vector<uint8_t>& bytes, const char* prefix, size_t offset = 0) {
  const size_t length = std::strlen(prefix);
  return bytes.size() >= offset + length &&
         std::memcmp(bytes.data() + offset, prefix, length) == 0;
}

inline bool IsPng(const std::vector<uint8_t>& bytes) { return StartsWith(bytes, "\x89PNG"); }
inline bool IsJpeg(const std::vector<uint8_t>& bytes) { return StartsWith(bytes, "\xFF\xD8\xFF"); }
inline bool IsWebp(const std::vector<uint8_t>& bytes) {
  return StartsWith(bytes, "RIFF") && StartsWith(bytes, "WEBP", 8);
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_IMAGE_TEST_UTILS_H_
