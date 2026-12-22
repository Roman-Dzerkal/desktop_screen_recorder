#include "mf_video_encoder.h"

#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "mf_common.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// H.264 needs even dimensions.
uint32_t EvenFloor(uint32_t value) { return value & ~1u; }

// Sets the attributes shared by the input and output media types.
HRESULT SetVideoFormat(IMFMediaType* type, const GUID& subtype, uint32_t width,
                       uint32_t height, uint32_t fps) {
  HRESULT hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, subtype);
  if (SUCCEEDED(hr)) {
    hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  }
  if (SUCCEEDED(hr)) hr = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, width, height);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, fps, 1);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
  return hr;
}

// Marks |type| as BT.709 studio range, how NV12 frames are converted on the GPU.
// On the H.264 type it is also written to the stream for players.
HRESULT SetBt709StudioRange(IMFMediaType* type) {
  HRESULT hr = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
  return hr;
}

// Name of the software H.264 encoder Windows ranks first, the one the Sink
// Writer picks. Needed because the Windows encoder carries neither
// MFT_FRIENDLY_NAME_Attribute nor its CLSID. Empty if there is none.
std::wstring FirstSoftwareH264EncoderName() {
  MFT_REGISTER_TYPE_INFO output{MFMediaType_Video, MFVideoFormat_H264};
  IMFActivate** activates = nullptr;
  UINT32 count = 0;
  if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                       MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, nullptr, &output,
                       &activates, &count))) {
    return {};
  }
  std::wstring result;
  for (UINT32 i = 0; i < count; ++i) {
    wchar_t name[256] = {};
    if (i == 0 && SUCCEEDED(activates[i]->GetString(MFT_FRIENDLY_NAME_Attribute, name, 256,
                                                     nullptr))) {
      result = name;
    }
    activates[i]->Release();
  }
  CoTaskMemFree(activates);
  return result;
}

bool IsNv12(PixelFormat format) { return format == PixelFormat::kNv12; }

}  // namespace

MfVideoEncoder::MfVideoEncoder(winrt::com_ptr<ID3D11Device> device,
                               bool allow_hardware)
    : device_(std::move(device)), allow_hardware_(allow_hardware) {
  EnsureMediaFoundationStarted();
  device_->GetImmediateContext(context_.put());
}

MfVideoEncoder::~MfVideoEncoder() {
  // Dropping an unfinalized writer leaves an incomplete file behind.
  writer_ = nullptr;
  staging_ = nullptr;
}

VideoSize MfVideoEncoder::Open(const VideoEncoderConfig& config) {
  width_ = EvenFloor(config.width);
  height_ = EvenFloor(config.height);
  fps_ = config.fps;
  bitrate_ = config.bitrate;
  audio_ = config.audio;
  format_ = config.format;
  if (width_ == 0 || height_ == 0 || fps_ == 0 || bitrate_ == 0) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Invalid video size, frame rate or bitrate.");
  }

  HRESULT hr = CreateWriter(config.output_path, allow_hardware_);
  if (allow_hardware_ && FAILED(hr) &&
      FileOpenErrorCode(hr, ErrorCode::kEncoderUnavailable) == ErrorCode::kEncoderUnavailable) {
    hr = CreateWriter(config.output_path, /*hardware=*/false);
  }
  if (FAILED(hr)) {
    DeleteFileW(config.output_path.c_str());  // Remove a half-created file.
    throw RecorderErrorException(
        FileOpenErrorCode(hr, ErrorCode::kEncoderUnavailable), DescribeHresult("Failed to create the H.264/MP4 writer", hr),
        hr);
  }
  info_ = InspectEncoder();
  is_hardware_ = allow_hardware_ && info_.hardware;
  return {width_, height_};
}

EncoderInfo MfVideoEncoder::InspectEncoder() const {
  EncoderInfo info;
  auto writer = writer_.try_as<IMFSinkWriterEx>();
  if (!writer) return info;
  // The stream's transforms are the color converter (if any) and the encoder.
  for (DWORD index = 0;; ++index) {
    GUID category = GUID_NULL;
    winrt::com_ptr<IMFTransform> transform;
    if (FAILED(writer->GetTransformForStream(stream_index_, index, &category,
                                             transform.put()))) {
      return info;
    }
    if (category != MFT_CATEGORY_VIDEO_ENCODER) continue;
    winrt::com_ptr<IMFAttributes> attributes;
    if (FAILED(transform->GetAttributes(attributes.put()))) return info;
    UINT32 length = 0;
    // Only hardware MFTs carry a hardware URL.
    info.hardware =
        SUCCEEDED(attributes->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &length));
    wchar_t name[256] = {};
    if (SUCCEEDED(attributes->GetString(MFT_FRIENDLY_NAME_Attribute, name, 256, nullptr))) {
      info.name = name;
    }
    if (info.name.empty() && !info.hardware) info.name = FirstSoftwareH264EncoderName();
    return info;
  }
}

HRESULT MfVideoEncoder::CreateWriter(const std::wstring& path, bool hardware) {
  writer_ = nullptr;

  winrt::com_ptr<IMFAttributes> attributes;
  HRESULT hr = MFCreateAttributes(attributes.put(), 2);
  if (SUCCEEDED(hr)) {
    hr = attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS,
                               hardware ? TRUE : FALSE);
  }
  if (SUCCEEDED(hr)) {
    hr = attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE,
                             MFTranscodeContainerType_MPEG4);
  }
  if (SUCCEEDED(hr) && hardware) {
    // Give hardware encoders our D3D device. Without it the driver's MFT
    // creates its own device per recording and leaked ~14 handles each time.
    hr = EnsureDeviceManager();
    if (SUCCEEDED(hr)) {
      hr = attributes->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, device_manager_.get());
    }
  }

  winrt::com_ptr<IMFSinkWriter> writer;
  if (SUCCEEDED(hr)) {
    hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, attributes.get(),
                                   writer.put());
  }

  winrt::com_ptr<IMFMediaType> output;
  if (SUCCEEDED(hr)) hr = MFCreateMediaType(output.put());
  if (SUCCEEDED(hr)) {
    hr = SetVideoFormat(output.get(), MFVideoFormat_H264, width_, height_, fps_);
  }
  if (SUCCEEDED(hr)) {
    hr = output->SetUINT32(MF_MT_AVG_BITRATE, bitrate_);
  }
  if (SUCCEEDED(hr)) {
    hr = output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
  }
  if (SUCCEEDED(hr) && IsNv12(format_)) hr = SetBt709StudioRange(output.get());
  if (SUCCEEDED(hr)) hr = writer->AddStream(output.get(), &stream_index_);

  winrt::com_ptr<IMFMediaType> input;
  if (SUCCEEDED(hr)) hr = MFCreateMediaType(input.put());
  if (SUCCEEDED(hr)) {
    hr = SetVideoFormat(input.get(), IsNv12(format_) ? MFVideoFormat_NV12 : MFVideoFormat_RGB32,
                        width_, height_, fps_);
  }
  if (SUCCEEDED(hr)) {
    // Positive stride: rows are top-down, as in the D3D texture.
    hr = input->SetUINT32(MF_MT_DEFAULT_STRIDE, IsNv12(format_) ? width_ : width_ * 4);
  }
  if (SUCCEEDED(hr) && IsNv12(format_)) hr = SetBt709StudioRange(input.get());
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
  if (SUCCEEDED(hr)) {
    hr = writer->SetInputMediaType(stream_index_, input.get(), nullptr);
  }
  if (SUCCEEDED(hr) && audio_) hr = AddAacStream(writer.get(), *audio_, &audio_stream_index_);
  if (SUCCEEDED(hr)) hr = writer->BeginWriting();

  if (SUCCEEDED(hr)) writer_ = std::move(writer);
  return hr;
}

HRESULT MfVideoEncoder::EnsureDeviceManager() {
  if (device_manager_) return S_OK;
  UINT reset_token = 0;
  winrt::com_ptr<IMFDXGIDeviceManager> manager;
  HRESULT hr = MFCreateDXGIDeviceManager(&reset_token, manager.put());
  if (SUCCEEDED(hr)) hr = manager->ResetDevice(device_.get(), reset_token);
  if (SUCCEEDED(hr)) device_manager_ = std::move(manager);
  return hr;
}

void MfVideoEncoder::EnsureStagingTexture() {
  if (staging_) return;
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = width_;
  desc.Height = height_;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = IsNv12(format_) ? DXGI_FORMAT_NV12 : DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  CheckHresult(device_->CreateTexture2D(&desc, nullptr, staging_.put()),
        ErrorCode::kRecordingFailed, "Failed to create a staging texture");
}

void MfVideoEncoder::WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                                int64_t duration_hns) {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 "The encoder is not open.");
  }
  EnsureStagingTexture();

  D3D11_TEXTURE2D_DESC source{};
  frame->GetDesc(&source);
  const D3D11_BOX box{0, 0, 0, std::min(width_, source.Width),
                      std::min(height_, source.Height), 1};
  context_->CopySubresourceRegion(staging_.get(), 0, 0, 0, 0, frame, 0, &box);

  // NV12: a Y plane of width x height bytes, then the interleaved UV plane of
  // width x height / 2 bytes, both with the same pitch. RGB32: 4 bytes a pixel.
  const bool nv12 = IsNv12(format_);
  const DWORD stride = nv12 ? width_ : width_ * 4;
  const DWORD size = nv12 ? width_ * height_ * 3 / 2 : stride * height_;
  winrt::com_ptr<IMFMediaBuffer> buffer;
  CheckHresult(MFCreateMemoryBuffer(size, buffer.put()), ErrorCode::kRecordingFailed,
        "Failed to allocate a frame buffer");

  BYTE* destination = nullptr;
  CheckHresult(buffer->Lock(&destination, nullptr, nullptr),
        ErrorCode::kRecordingFailed, "Failed to lock a frame buffer");
  D3D11_MAPPED_SUBRESOURCE mapped{};
  HRESULT hr = context_->Map(staging_.get(), 0, D3D11_MAP_READ, 0, &mapped);
  if (SUCCEEDED(hr)) {
    const auto* source_data = static_cast<const BYTE*>(mapped.pData);
    hr = MFCopyImage(destination, static_cast<LONG>(stride), source_data,
                     static_cast<LONG>(mapped.RowPitch), stride, height_);
    if (SUCCEEDED(hr) && nv12) {
      hr = MFCopyImage(destination + stride * height_, static_cast<LONG>(stride),
                       source_data + mapped.RowPitch * height_,
                       static_cast<LONG>(mapped.RowPitch), stride, height_ / 2);
    }
    context_->Unmap(staging_.get(), 0);
  }
  buffer->Unlock();
  CheckHresult(hr, ErrorCode::kRecordingFailed, "Failed to read a frame from the GPU");
  CheckHresult(buffer->SetCurrentLength(size), ErrorCode::kRecordingFailed,
        "Failed to set the frame buffer length");

  winrt::com_ptr<IMFSample> sample;
  CheckHresult(MFCreateSample(sample.put()), ErrorCode::kRecordingFailed,
        "Failed to create a sample");
  CheckHresult(sample->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
        "Failed to add a buffer to the sample");
  CheckHresult(sample->SetSampleTime(timestamp_hns), ErrorCode::kRecordingFailed,
        "Failed to set the sample time");
  CheckHresult(sample->SetSampleDuration(duration_hns), ErrorCode::kRecordingFailed,
        "Failed to set the sample duration");
  CheckHresult(writer_->WriteSample(stream_index_, sample.get()),
        ErrorCode::kRecordingFailed, "Failed to encode a frame");
}

void MfVideoEncoder::WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) {
  if (!writer_ || !audio_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The audio track is not open.");
  }
  const winrt::com_ptr<IMFSample> sample =
      CreatePcm16Sample(samples, frames, timestamp_hns, *audio_);
  // The Sink Writer is thread-safe; no lock is held here, so a video write
  // that waits for the encoder cannot block the audio thread.
  CheckHresult(writer_->WriteSample(audio_stream_index_, sample.get()), ErrorCode::kRecordingFailed,
        "Failed to encode audio");
}

void MfVideoEncoder::Finalize() {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                 "The encoder is not open.");
  }
  const HRESULT hr = writer_->Finalize();
  writer_ = nullptr;
  staging_ = nullptr;
  CheckHresult(hr, ErrorCode::kFinalizationFailed, "Failed to finalize the MP4 file");
}

}  // namespace desktop_screen_recorder
