#include "wic_image_encoder.h"

#include <unknwn.h>
#include <wincodec.h>

#include <winrt/base.h>

#include <algorithm>

#include "error_from_exception.h"

namespace desktop_screen_recorder {

std::unique_ptr<WicImageEncoder> WicImageEncoder::Png() {
  return std::unique_ptr<WicImageEncoder>(new WicImageEncoder(GUID_ContainerFormatPng, false));
}

std::unique_ptr<WicImageEncoder> WicImageEncoder::Jpeg() {
  return std::unique_ptr<WicImageEncoder>(new WicImageEncoder(GUID_ContainerFormatJpeg, true));
}

std::vector<uint8_t> WicImageEncoder::Encode(const BgraImage& image, uint32_t quality) const {
  try {
    auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    winrt::com_ptr<IStream> stream;
    winrt::check_hresult(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()));

    winrt::com_ptr<IWICBitmapEncoder> encoder;
    winrt::check_hresult(factory->CreateEncoder(container_, nullptr, encoder.put()));
    winrt::check_hresult(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));

    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    winrt::com_ptr<IPropertyBag2> options;
    winrt::check_hresult(encoder->CreateNewFrame(frame.put(), options.put()));
    if (lossy_) {
      PROPBAG2 option{};
      option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
      VARIANT value;
      VariantInit(&value);
      value.vt = VT_R4;
      value.fltVal = static_cast<float>(std::clamp<uint32_t>(quality, 1, 100)) / 100.0f;
      winrt::check_hresult(options->Write(1, &option, &value));
    }
    winrt::check_hresult(frame->Initialize(options.get()));
    winrt::check_hresult(frame->SetSize(image.width, image.height));
    // The image is opaque, so alpha is dropped; WriteSource converts.
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    winrt::check_hresult(frame->SetPixelFormat(&format));

    winrt::com_ptr<IWICBitmap> bitmap;
    winrt::check_hresult(factory->CreateBitmapFromMemory(
        image.width, image.height, GUID_WICPixelFormat32bppBGRA, image.stride(),
        static_cast<UINT>(image.pixels.size()), const_cast<BYTE*>(image.pixels.data()),
        bitmap.put()));
    winrt::check_hresult(frame->WriteSource(bitmap.get(), nullptr));
    winrt::check_hresult(frame->Commit());
    winrt::check_hresult(encoder->Commit());

    STATSTG stat{};
    winrt::check_hresult(stream->Stat(&stat, STATFLAG_NONAME));
    std::vector<uint8_t> bytes(static_cast<size_t>(stat.cbSize.QuadPart));
    winrt::check_hresult(stream->Seek(LARGE_INTEGER{}, STREAM_SEEK_SET, nullptr));
    ULONG read = 0;
    winrt::check_hresult(stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &read));
    bytes.resize(read);
    return bytes;
  } catch (const winrt::hresult_error& e) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Could not encode the image: " + winrt::to_string(e.message()),
                                 e.code());
  }
}

}  // namespace desktop_screen_recorder
