#include "mf_gpu_video_encoder.h"

#include <algorithm>

#include "hresult_errors.h"
#include "mf_common.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// Textures in flight between us and the encoder. 8 were enough at 60 fps in
// the spike; a few more absorb hiccups.
constexpr size_t kPoolSize = 12;
constexpr auto kTextureTimeout = std::chrono::seconds(5);

}  // namespace

MfGpuVideoEncoder::MfGpuVideoEncoder(winrt::com_ptr<ID3D11Device> device)
    : device_(std::move(device)) {
  EnsureMediaFoundationStarted();
  device_->GetImmediateContext(context_.put());
}

MfGpuVideoEncoder::~MfGpuVideoEncoder() { Close(); }

void MfGpuVideoEncoder::Close() {
  // The encoder first: it releases the samples, which return the textures.
  encoder_.reset();
  writer_ = nullptr;  // Dropping an unfinalized writer leaves an incomplete file.
  pool_.reset();
  device_manager_ = nullptr;
}

VideoSize MfGpuVideoEncoder::Open(const VideoEncoderConfig& config) {
  if (config.format != PixelFormat::kNv12) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "The GPU encoder takes NV12 frames only.");
  }
  width_ = config.width & ~1u;
  height_ = config.height & ~1u;
  audio_ = config.audio;
  if (width_ == 0 || height_ == 0 || config.fps == 0 || config.bitrate == 0) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "Invalid video size, frame rate or bitrate.");
  }

  UINT token = 0;
  CheckHresult(MFCreateDXGIDeviceManager(&token, device_manager_.put()),
               ErrorCode::kEncoderUnavailable, "Failed to create a DXGI device manager");
  CheckHresult(device_manager_->ResetDevice(device_.get(), token), ErrorCode::kEncoderUnavailable,
               "Failed to share the GPU with the encoder");
  encoder_ = std::make_unique<HardwareH264Encoder>(
      device_manager_.get(), HardwareH264Config{width_, height_, config.fps, config.bitrate});
  info_ = {true, encoder_->name()};
  pool_ = std::make_unique<TrackedTexturePool>(device_.get(), width_, height_, DXGI_FORMAT_NV12,
                                               kPoolSize);

  winrt::com_ptr<IMFAttributes> attributes;
  HRESULT hr = MFCreateAttributes(attributes.put(), 1);
  if (SUCCEEDED(hr)) {
    hr = attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
  }
  winrt::com_ptr<IMFSinkWriter> writer;
  if (SUCCEEDED(hr)) {
    hr = MFCreateSinkWriterFromURL(config.output_path.c_str(), nullptr, attributes.get(),
                                   writer.put());
  }
  // The H.264 goes in as it is: the Sink Writer only muxes it.
  winrt::com_ptr<IMFMediaType> h264 = encoder_->OutputType();
  if (SUCCEEDED(hr)) hr = writer->AddStream(h264.get(), &video_stream_);
  if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(video_stream_, h264.get(), nullptr);
  if (SUCCEEDED(hr) && audio_) hr = AddAacStream(writer.get(), *audio_, &audio_stream_);
  if (SUCCEEDED(hr)) hr = writer->BeginWriting();
  if (FAILED(hr)) {
    writer = nullptr;
    Close();
    DeleteFileW(config.output_path.c_str());  // Remove a half-created file.
    throw RecorderErrorException(FileOpenErrorCode(hr, ErrorCode::kEncoderUnavailable),
                                 DescribeHresult("Failed to create the MP4 writer", hr), hr);
  }
  writer_ = std::move(writer);
  return {width_, height_};
}

void MfGpuVideoEncoder::WriteFrame(ID3D11Texture2D* frame, int64_t timestamp_hns,
                                   int64_t duration_hns) {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The encoder is not open.");
  }
  // |frame| is reused by the next Process(); the encoder gets a copy that
  // stays on the GPU until it is done with it.
  const size_t slot = pool_->Acquire(kTextureTimeout);
  D3D11_TEXTURE2D_DESC source{};
  frame->GetDesc(&source);
  const D3D11_BOX box{0, 0, 0, std::min(width_, source.Width), std::min(height_, source.Height),
                      1};
  context_->CopySubresourceRegion(pool_->texture(slot), 0, 0, 0, 0, frame, 0, &box);
  const winrt::com_ptr<IMFSample> sample = pool_->CreateSample(slot, timestamp_hns, duration_hns);
  encoder_->Encode(sample.get(), [this](IMFSample* encoded) { WriteEncoded(encoded); });
}

void MfGpuVideoEncoder::WriteEncoded(IMFSample* sample) {
  CheckHresult(writer_->WriteSample(video_stream_, sample), ErrorCode::kRecordingFailed,
               "Failed to write H.264 to the MP4 file");
}

void MfGpuVideoEncoder::WriteAudio(const float* samples, uint32_t frames,
                                   int64_t timestamp_hns) {
  if (!writer_ || !audio_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The audio track is not open.");
  }
  const winrt::com_ptr<IMFSample> sample =
      CreatePcm16Sample(samples, frames, timestamp_hns, *audio_);
  // The Sink Writer is thread-safe; no lock of ours, so a video write that
  // waits for the encoder cannot block the audio thread.
  CheckHresult(writer_->WriteSample(audio_stream_, sample.get()), ErrorCode::kRecordingFailed,
               "Failed to encode audio");
}

void MfGpuVideoEncoder::Finalize() {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed, "The encoder is not open.");
  }
  HRESULT hr = S_OK;
  try {
    encoder_->Drain([this](IMFSample* encoded) { WriteEncoded(encoded); });
  } catch (const RecorderErrorException& e) {
    hr = e.error().hresult.value_or(E_FAIL);
  }
  if (SUCCEEDED(hr)) hr = writer_->Finalize();
  writer_ = nullptr;
  Close();
  CheckHresult(hr, ErrorCode::kFinalizationFailed, "Failed to finalize the MP4 file");
}

}  // namespace desktop_screen_recorder
