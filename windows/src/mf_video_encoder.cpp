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

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// H.264 needs even dimensions.
uint32_t EvenFloor(uint32_t value) { return value & ~1u; }

std::string Describe(const char* what, HRESULT hr) {
  char code[16];
  std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
  return std::string(what) + " (HRESULT " + code + ").";
}

void Check(HRESULT hr, ErrorCode code, const char* what) {
  if (FAILED(hr)) throw RecorderErrorException(code, Describe(what, hr), hr);
}

ErrorCode OpenErrorCode(HRESULT hr) {
  switch (hr) {
    case E_ACCESSDENIED:
    case HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION):
    case HRESULT_FROM_WIN32(ERROR_WRITE_PROTECT):
      return ErrorCode::kFileAccessDenied;
    case HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND):
    case HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND):
    case HRESULT_FROM_WIN32(ERROR_INVALID_NAME):
    case HRESULT_FROM_WIN32(ERROR_BAD_PATHNAME):
    case HRESULT_FROM_WIN32(ERROR_INVALID_DRIVE):
      return ErrorCode::kInvalidOutputPath;
    default:
      return ErrorCode::kEncoderUnavailable;
  }
}

// Starts Media Foundation once for the whole process and never shuts it
// down: the Sink Writer releases its internals asynchronously after
// Finalize(), and an MFShutdown() per recording leaked ~24 handles each time.
void EnsureMediaFoundationStarted() {
  static const HRESULT result = MFStartup(MF_VERSION, MFSTARTUP_LITE);
  Check(result, ErrorCode::kEncoderUnavailable, "Failed to start Media Foundation");
}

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
  if (width_ == 0 || height_ == 0 || fps_ == 0 || bitrate_ == 0) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Invalid video size, frame rate or bitrate.");
  }

  HRESULT hr = CreateWriter(config.output_path, allow_hardware_);
  if (allow_hardware_ && FAILED(hr) &&
      OpenErrorCode(hr) == ErrorCode::kEncoderUnavailable) {
    hr = CreateWriter(config.output_path, /*hardware=*/false);
  }
  if (FAILED(hr)) {
    DeleteFileW(config.output_path.c_str());  // Remove a half-created file.
    throw RecorderErrorException(
        OpenErrorCode(hr), Describe("Failed to create the H.264/MP4 writer", hr),
        hr);
  }
  is_hardware_ = allow_hardware_ && UsesHardwareEncoder();
  return {width_, height_};
}

bool MfVideoEncoder::UsesHardwareEncoder() const {
  auto writer = writer_.try_as<IMFSinkWriterEx>();
  if (!writer) return false;
  // The stream's transforms are the color converter (if any) and the encoder.
  for (DWORD index = 0;; ++index) {
    GUID category = GUID_NULL;
    winrt::com_ptr<IMFTransform> transform;
    if (FAILED(writer->GetTransformForStream(stream_index_, index, &category,
                                             transform.put()))) {
      return false;
    }
    if (category != MFT_CATEGORY_VIDEO_ENCODER) continue;
    winrt::com_ptr<IMFAttributes> attributes;
    UINT32 length = 0;
    // Only hardware MFTs carry a hardware URL.
    return SUCCEEDED(transform->GetAttributes(attributes.put())) &&
           SUCCEEDED(attributes->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &length));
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
  if (SUCCEEDED(hr)) hr = writer->AddStream(output.get(), &stream_index_);

  winrt::com_ptr<IMFMediaType> input;
  if (SUCCEEDED(hr)) hr = MFCreateMediaType(input.put());
  if (SUCCEEDED(hr)) {
    hr = SetVideoFormat(input.get(), MFVideoFormat_RGB32, width_, height_, fps_);
  }
  if (SUCCEEDED(hr)) {
    // Positive stride: rows are top-down, as in the D3D texture.
    hr = input->SetUINT32(MF_MT_DEFAULT_STRIDE, width_ * 4);
  }
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
  if (SUCCEEDED(hr)) {
    hr = writer->SetInputMediaType(stream_index_, input.get(), nullptr);
  }
  if (SUCCEEDED(hr) && audio_) hr = AddAudioStream(writer.get());
  if (SUCCEEDED(hr)) hr = writer->BeginWriting();

  if (SUCCEEDED(hr)) writer_ = std::move(writer);
  return hr;
}

HRESULT MfVideoEncoder::AddAudioStream(IMFSinkWriter* writer) {
  const AudioStreamConfig& audio = *audio_;
  winrt::com_ptr<IMFMediaType> output;
  HRESULT hr = MFCreateMediaType(output.put());
  if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio.sample_rate);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio.channels);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, audio.bitrate / 8);
  if (SUCCEEDED(hr)) hr = writer->AddStream(output.get(), &audio_stream_index_);

  // The AAC encoder takes 16-bit PCM; WriteAudio() converts.
  winrt::com_ptr<IMFMediaType> input;
  if (SUCCEEDED(hr)) hr = MFCreateMediaType(input.put());
  if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio.sample_rate);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio.channels);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, audio.channels * 2);
  if (SUCCEEDED(hr)) {
    hr = input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                          audio.sample_rate * audio.channels * 2);
  }
  if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(audio_stream_index_, input.get(), nullptr);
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
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  Check(device_->CreateTexture2D(&desc, nullptr, staging_.put()),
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

  const DWORD stride = width_ * 4;
  const DWORD size = stride * height_;
  winrt::com_ptr<IMFMediaBuffer> buffer;
  Check(MFCreateMemoryBuffer(size, buffer.put()), ErrorCode::kRecordingFailed,
        "Failed to allocate a frame buffer");

  BYTE* destination = nullptr;
  Check(buffer->Lock(&destination, nullptr, nullptr),
        ErrorCode::kRecordingFailed, "Failed to lock a frame buffer");
  D3D11_MAPPED_SUBRESOURCE mapped{};
  HRESULT hr = context_->Map(staging_.get(), 0, D3D11_MAP_READ, 0, &mapped);
  if (SUCCEEDED(hr)) {
    hr = MFCopyImage(destination, static_cast<LONG>(stride),
                     static_cast<const BYTE*>(mapped.pData),
                     static_cast<LONG>(mapped.RowPitch), stride, height_);
    context_->Unmap(staging_.get(), 0);
  }
  buffer->Unlock();
  Check(hr, ErrorCode::kRecordingFailed, "Failed to read a frame from the GPU");
  Check(buffer->SetCurrentLength(size), ErrorCode::kRecordingFailed,
        "Failed to set the frame buffer length");

  winrt::com_ptr<IMFSample> sample;
  Check(MFCreateSample(sample.put()), ErrorCode::kRecordingFailed,
        "Failed to create a sample");
  Check(sample->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
        "Failed to add a buffer to the sample");
  Check(sample->SetSampleTime(timestamp_hns), ErrorCode::kRecordingFailed,
        "Failed to set the sample time");
  Check(sample->SetSampleDuration(duration_hns), ErrorCode::kRecordingFailed,
        "Failed to set the sample duration");
  Check(writer_->WriteSample(stream_index_, sample.get()),
        ErrorCode::kRecordingFailed, "Failed to encode a frame");
}

void MfVideoEncoder::WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) {
  if (!writer_ || !audio_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The audio track is not open.");
  }
  const uint32_t values = frames * audio_->channels;
  const DWORD size = values * sizeof(int16_t);
  winrt::com_ptr<IMFMediaBuffer> buffer;
  Check(MFCreateMemoryBuffer(size, buffer.put()), ErrorCode::kRecordingFailed,
        "Failed to allocate an audio buffer");
  BYTE* destination = nullptr;
  Check(buffer->Lock(&destination, nullptr, nullptr), ErrorCode::kRecordingFailed,
        "Failed to lock an audio buffer");
  auto* pcm = reinterpret_cast<int16_t*>(destination);
  for (uint32_t i = 0; i < values; ++i) {
    const float value = std::clamp(samples[i], -1.0f, 1.0f);
    pcm[i] = static_cast<int16_t>(value * 32767.0f);
  }
  buffer->Unlock();
  Check(buffer->SetCurrentLength(size), ErrorCode::kRecordingFailed,
        "Failed to set the audio buffer length");

  winrt::com_ptr<IMFSample> sample;
  Check(MFCreateSample(sample.put()), ErrorCode::kRecordingFailed, "Failed to create a sample");
  Check(sample->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
        "Failed to add a buffer to the sample");
  Check(sample->SetSampleTime(timestamp_hns), ErrorCode::kRecordingFailed,
        "Failed to set the sample time");
  Check(sample->SetSampleDuration(int64_t{frames} * 10'000'000 / audio_->sample_rate),
        ErrorCode::kRecordingFailed, "Failed to set the sample duration");
  // The Sink Writer is thread-safe; no lock is held here, so a video write
  // that waits for the encoder cannot block the audio thread.
  Check(writer_->WriteSample(audio_stream_index_, sample.get()), ErrorCode::kRecordingFailed,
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
  Check(hr, ErrorCode::kFinalizationFailed, "Failed to finalize the MP4 file");
}

}  // namespace desktop_screen_recorder
