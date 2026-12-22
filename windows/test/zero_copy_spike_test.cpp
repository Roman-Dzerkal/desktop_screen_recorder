// Spike for 0.5.0 (not production code). Compares ways of feeding 1080p60
// frames that are already on the GPU to the H.264 encoder:
//   - today's MfVideoEncoder (BGRA read back into memory), software and hardware;
//   - software encoder fed NV12 read back from the GPU (color converted on the GPU);
//   - hardware encoder fed D3D11 textures directly, BGRA or NV12 (zero copy),
//     through the Sink Writer or through our own driver of the async MFT with
//     the Sink Writer only muxing the H.264.
// For each: which encoder the Sink Writer picked, whether it is D3D11-aware,
// CPU use, whether the decoded colors are right, and OS handles per recording.
// Run with --gtest_also_run_disabled_tests --gtest_filter=*ZeroCopySpike*.
// DSR_SPIKE_RECORDINGS sets the recordings of the handle test (default 40);
// DSR_SPIKE_SHARED_MANAGER=1 shares one DXGI device manager between them.

#include <windows.h>
#include <unknwn.h>
#include <codecapi.h>
#include <d3d11_1.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>

#include <winrt/base.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "src/d3d11_device.h"
#include "src/hresult_errors.h"
#include "src/mf_common.h"
#include "src/mf_video_encoder.h"
#include "test/audio_test_utils.h"
#include "test/test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr uint32_t kWidth = 1920;
constexpr uint32_t kHeight = 1080;
constexpr uint32_t kFps = 60;
constexpr uint32_t kBitrate = 18'000'000;  // About "medium" at 1080p60.

// Red channel of frame |index| of the synthetic video (green and blue fixed).
uint8_t RedOf(int64_t index) { return static_cast<uint8_t>(40 + (index % 8) * 25); }

void Check(HRESULT hr, const char* what) { CheckHresult(hr, ErrorCode::kRecordingFailed, what); }

// --- Synthetic frames ------------------------------------------------------

// A BGRA texture cleared to a different color for every frame.
class FrameSource {
 public:
  explicit FrameSource(ID3D11Device* device) {
    device->GetImmediateContext(context_.put());
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = kWidth;
    desc.Height = kHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Check(device->CreateTexture2D(&desc, nullptr, texture_.put()), "frame texture");
    Check(device->CreateRenderTargetView(texture_.get(), nullptr, view_.put()), "frame view");
  }

  ID3D11Texture2D* Render(int64_t index) {
    const float color[4] = {RedOf(index) / 255.0f, 0.3f, 0.6f, 1.0f};
    context_->ClearRenderTargetView(view_.get(), color);
    return texture_.get();
  }

 private:
  winrt::com_ptr<ID3D11DeviceContext> context_;
  winrt::com_ptr<ID3D11Texture2D> texture_;
  winrt::com_ptr<ID3D11RenderTargetView> view_;
};

// --- BGRA -> NV12 on the GPU (D3D11 video processor) -----------------------

class GpuNv12Converter {
 public:
  explicit GpuNv12Converter(ID3D11Device* device) {
    winrt::com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    winrt::com_ptr<ID3D11Device> owned;
    owned.copy_from(device);
    video_device_ = owned.as<ID3D11VideoDevice>();
    video_context_ = context.as<ID3D11VideoContext1>();

    D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
    content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    content.InputWidth = kWidth;
    content.InputHeight = kHeight;
    content.OutputWidth = kWidth;
    content.OutputHeight = kHeight;
    content.InputFrameRate = {kFps, 1};
    content.OutputFrameRate = {kFps, 1};
    content.Usage = D3D11_VIDEO_USAGE_OPTIMAL_SPEED;
    Check(video_device_->CreateVideoProcessorEnumerator(&content, enumerator_.put()),
          "video processor enumerator");
    UINT support = 0;
    Check(enumerator_->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &support), "NV12 support");
    if (!(support & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT)) {
      throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                   "The video processor cannot output NV12.");
    }
    Check(video_device_->CreateVideoProcessor(enumerator_.get(), 0, processor_.put()),
          "video processor");
    video_context_->VideoProcessorSetStreamAutoProcessingMode(processor_.get(), 0, FALSE);
    // Full-range RGB in, BT.709 limited-range YCbCr out (what players expect for HD).
    video_context_->VideoProcessorSetStreamColorSpace1(processor_.get(), 0,
                                                       DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    video_context_->VideoProcessorSetOutputColorSpace1(
        processor_.get(), DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709);
  }

  void Convert(ID3D11Texture2D* bgra, ID3D11Texture2D* nv12) {
    auto& input = inputs_[bgra];
    if (!input) {
      D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC desc{};
      desc.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
      Check(video_device_->CreateVideoProcessorInputView(bgra, enumerator_.get(), &desc,
                                                         input.put()),
            "input view");
    }
    auto& output = outputs_[nv12];
    if (!output) {
      D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC desc{};
      desc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
      Check(video_device_->CreateVideoProcessorOutputView(nv12, enumerator_.get(), &desc,
                                                          output.put()),
            "output view");
    }
    D3D11_VIDEO_PROCESSOR_STREAM stream{};
    stream.Enable = TRUE;
    stream.pInputSurface = input.get();
    Check(video_context_->VideoProcessorBlt(processor_.get(), output.get(), 0, 1, &stream),
          "VideoProcessorBlt");
  }

 private:
  winrt::com_ptr<ID3D11VideoDevice> video_device_;
  winrt::com_ptr<ID3D11VideoContext1> video_context_;
  winrt::com_ptr<ID3D11VideoProcessorEnumerator> enumerator_;
  winrt::com_ptr<ID3D11VideoProcessor> processor_;
  std::map<ID3D11Texture2D*, winrt::com_ptr<ID3D11VideoProcessorInputView>> inputs_;
  std::map<ID3D11Texture2D*, winrt::com_ptr<ID3D11VideoProcessorOutputView>> outputs_;
};

winrt::com_ptr<ID3D11Texture2D> CreateTexture(ID3D11Device* device, DXGI_FORMAT format,
                                              UINT bind, D3D11_USAGE usage = D3D11_USAGE_DEFAULT,
                                              UINT cpu = 0) {
  D3D11_TEXTURE2D_DESC desc{};
  desc.Width = kWidth;
  desc.Height = kHeight;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = format;
  desc.SampleDesc.Count = 1;
  desc.Usage = usage;
  desc.BindFlags = bind;
  desc.CPUAccessFlags = cpu;
  winrt::com_ptr<ID3D11Texture2D> texture;
  Check(device->CreateTexture2D(&desc, nullptr, texture.put()), "texture");
  return texture;
}

// --- Texture pool with tracked samples ---------------------------------------

// Marks its slot free when the encoder releases the last reference to the
// sample that carried the slot's texture.
std::atomic<int> released{0};

struct SlotRelease : winrt::implements<SlotRelease, IMFAsyncCallback> {
  explicit SlotRelease(std::shared_ptr<std::atomic<bool>> busy) : busy_(std::move(busy)) {}
  HRESULT __stdcall GetParameters(DWORD*, DWORD*) noexcept override { return E_NOTIMPL; }
  HRESULT __stdcall Invoke(IMFAsyncResult*) noexcept override {
    busy_->store(false);
    ++released;
    return S_OK;
  }
  std::shared_ptr<std::atomic<bool>> busy_;
};

class TexturePool {
 public:
  TexturePool(ID3D11Device* device, DXGI_FORMAT format, size_t size) {
    for (size_t i = 0; i < size; ++i) {
      Slot slot;
      slot.texture = CreateTexture(device, format,
                                   D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
      slot.busy = std::make_shared<std::atomic<bool>>(false);
      slot.release = winrt::make<SlotRelease>(slot.busy);
      slots_.push_back(std::move(slot));
    }
  }

  // Waits for a free texture. Returns its index.
  size_t Acquire() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (true) {
      if (std::chrono::steady_clock::now() > deadline) {
        throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                     "No texture came back from the encoder in 3 s (" +
                                         std::to_string(released.load()) + " came back so far).");
      }
      for (size_t i = 0; i < slots_.size(); ++i) {
        bool expected = false;
        if (slots_[i].busy->compare_exchange_strong(expected, true)) return i;
      }
      ++waits_;
      Sleep(1);
    }
  }

  ID3D11Texture2D* texture(size_t i) const { return slots_[i].texture.get(); }

  winrt::com_ptr<IMFSample> Sample(size_t i, int64_t time, int64_t duration) {
    winrt::com_ptr<IMFTrackedSample> tracked;
    Check(MFCreateTrackedSample(tracked.put()), "tracked sample");
    auto sample = tracked.as<IMFSample>();
    // A new buffer per sample: a buffer we keep would hold the sample and the
    // allocator callback would never run.
    winrt::com_ptr<IMFMediaBuffer> buffer;
    Check(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D), slots_[i].texture.get(), 0, FALSE,
                                    buffer.put()),
          "DXGI surface buffer");
    DWORD length = 0;
    Check(buffer.as<IMF2DBuffer>()->GetContiguousLength(&length), "buffer length");
    Check(buffer->SetCurrentLength(length), "set length");
    Check(sample->AddBuffer(buffer.get()), "add buffer");
    Check(sample->SetSampleTime(time), "time");
    Check(sample->SetSampleDuration(duration), "duration");
    Check(tracked->SetAllocator(slots_[i].release.get(), nullptr), "allocator");
    return sample;
  }

  int waits() const { return waits_; }

 private:
  struct Slot {
    winrt::com_ptr<ID3D11Texture2D> texture;
    std::shared_ptr<std::atomic<bool>> busy;
    winrt::com_ptr<IMFAsyncCallback> release;
  };
  std::vector<Slot> slots_;
  int waits_ = 0;
};

// --- Encoders under test ---------------------------------------------------

struct EncoderInfo {
  bool hardware = false;
  bool d3d11_aware = false;
  std::string name;             // Friendly name of the H.264 encoder MFT.
  std::vector<std::string> chain;  // Every transform of the video stream.
};

std::string Narrow(const std::wstring& text) {
  std::string out;
  for (wchar_t c : text) out += c < 128 ? static_cast<char>(c) : '?';
  return out;
}

EncoderInfo Inspect(IMFSinkWriter* writer, DWORD stream) {
  EncoderInfo info;
  winrt::com_ptr<IMFSinkWriter> owned;
  owned.copy_from(writer);
  auto ex = owned.try_as<IMFSinkWriterEx>();
  if (!ex) return info;
  for (DWORD index = 0;; ++index) {
    GUID category = GUID_NULL;
    winrt::com_ptr<IMFTransform> transform;
    if (FAILED(ex->GetTransformForStream(stream, index, &category, transform.put()))) break;
    winrt::com_ptr<IMFAttributes> attributes;
    std::wstring name = L"?";
    if (SUCCEEDED(transform->GetAttributes(attributes.put()))) {
      wchar_t buffer[256] = {};
      if (SUCCEEDED(attributes->GetString(MFT_FRIENDLY_NAME_Attribute, buffer, 256, nullptr))) {
        name = buffer;
      }
    }
    const bool encoder = category == MFT_CATEGORY_VIDEO_ENCODER;
    info.chain.push_back((encoder ? "encoder: " : "other: ") + Narrow(name));
    if (encoder && attributes) {
      UINT32 length = 0;
      info.hardware =
          SUCCEEDED(attributes->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &length));
      info.d3d11_aware = MFGetAttributeUINT32(attributes.get(), MF_SA_D3D11_AWARE, FALSE) != 0;
      info.name = Narrow(name);
    }
  }
  return info;
}

class SpikeEncoder {
 public:
  virtual ~SpikeEncoder() = default;
  virtual void Write(ID3D11Texture2D* frame, int64_t time, int64_t duration) = 0;
  virtual void Finalize() = 0;
  virtual EncoderInfo info() = 0;
  virtual int pool_waits() const { return 0; }
  virtual void Diagnose() {}
};

// Today's production encoder.
class ProductionEncoder final : public SpikeEncoder {
 public:
  ProductionEncoder(winrt::com_ptr<ID3D11Device> device, bool hardware, const std::wstring& path)
      : encoder_(std::move(device), hardware) {
    encoder_.Open({path, kWidth, kHeight, kFps, kBitrate, std::nullopt});
  }
  void Write(ID3D11Texture2D* frame, int64_t time, int64_t duration) override {
    encoder_.WriteFrame(frame, time, duration);
  }
  void Finalize() override { encoder_.Finalize(); }
  EncoderInfo info() override {
    EncoderInfo info;
    info.hardware = encoder_.is_hardware();
    info.name = "(production MfVideoEncoder)";
    return info;
  }

 private:
  MfVideoEncoder encoder_;
};

HRESULT SetVideoType(IMFMediaType* type, const GUID& subtype) {
  HRESULT hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, subtype);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  if (SUCCEEDED(hr)) hr = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, kWidth, kHeight);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, kFps, 1);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
  if (SUCCEEDED(hr) && subtype == MFVideoFormat_NV12) {
    hr = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
  }
  return hr;
}

// A Sink Writer with an H.264 stream fed |input| (NV12 or RGB32).
winrt::com_ptr<IMFSinkWriter> CreateWriter(const std::wstring& path, const GUID& input,
                                           bool hardware, IMFDXGIDeviceManager* manager,
                                           DWORD* stream) {
  winrt::com_ptr<IMFAttributes> attributes;
  Check(MFCreateAttributes(attributes.put(), 3), "attributes");
  Check(attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hardware ? TRUE : FALSE),
        "hardware attribute");
  Check(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4),
        "container");
  if (manager) Check(attributes->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, manager), "manager");
  winrt::com_ptr<IMFSinkWriter> writer;
  Check(MFCreateSinkWriterFromURL(path.c_str(), nullptr, attributes.get(), writer.put()),
        "sink writer");

  winrt::com_ptr<IMFMediaType> output;
  Check(MFCreateMediaType(output.put()), "output type");
  Check(SetVideoType(output.get(), MFVideoFormat_H264), "output format");
  Check(output->SetUINT32(MF_MT_AVG_BITRATE, kBitrate), "bitrate");
  Check(output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main), "profile");
  if (input == MFVideoFormat_NV12) {
    Check(output->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709), "matrix");
    Check(output->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235), "range");
  }
  Check(writer->AddStream(output.get(), stream), "add stream");

  winrt::com_ptr<IMFMediaType> in;
  Check(MFCreateMediaType(in.put()), "input type");
  Check(SetVideoType(in.get(), input), "input format");
  Check(writer->SetInputMediaType(*stream, in.get(), nullptr), "input media type");
  Check(writer->BeginWriting(), "begin writing");
  return writer;
}

// With DSR_SPIKE_SHARED_MANAGER=1 one device manager serves every recording.
winrt::com_ptr<IMFDXGIDeviceManager> SharedManager(ID3D11Device* device) {
  static winrt::com_ptr<IMFDXGIDeviceManager> shared;
  static ID3D11Device* shared_device = nullptr;
  const bool share = GetEnvironmentVariableW(L"DSR_SPIKE_SHARED_MANAGER", nullptr, 0) > 0;
  if (share && shared && shared_device == device) return shared;
  winrt::com_ptr<IMFDXGIDeviceManager> manager;
  UINT token = 0;
  Check(MFCreateDXGIDeviceManager(&token, manager.put()), "device manager");
  Check(manager->ResetDevice(device, token), "reset device");
  if (share) {
    shared = manager;
    shared_device = device;
  }
  return manager;
}

// Hardware encoder fed textures directly: BGRA copies or NV12 converted on the GPU.
class TextureEncoder final : public SpikeEncoder {
 public:
  TextureEncoder(winrt::com_ptr<ID3D11Device> device, bool nv12, const std::wstring& path)
      : device_(std::move(device)),
        nv12_(nv12),
        pool_(device_.get(), nv12 ? DXGI_FORMAT_NV12 : DXGI_FORMAT_B8G8R8A8_UNORM, 8) {
    device_->GetImmediateContext(context_.put());
    if (nv12_) converter_ = std::make_unique<GpuNv12Converter>(device_.get());
    manager_ = SharedManager(device_.get());
    writer_ = CreateWriter(path, nv12 ? MFVideoFormat_NV12 : MFVideoFormat_RGB32,
                           /*hardware=*/true, manager_.get(), &stream_);
  }

  void Write(ID3D11Texture2D* frame, int64_t time, int64_t duration) override {
    const size_t slot = pool_.Acquire();
    if (nv12_) {
      converter_->Convert(frame, pool_.texture(slot));
    } else {
      context_->CopyResource(pool_.texture(slot), frame);
    }
    auto sample = pool_.Sample(slot, time, duration);
    Check(writer_->WriteSample(stream_, sample.get()), "write sample");
  }

  void Finalize() override { Check(writer_->Finalize(), "finalize"); }
  EncoderInfo info() override { return Inspect(writer_.get(), stream_); }
  int pool_waits() const override { return pool_.waits(); }
  void Diagnose() override {
    MF_SINK_WRITER_STATISTICS stats{sizeof(stats)};
    if (SUCCEEDED(writer_->GetStatistics(stream_, &stats))) {
      std::printf("      received %llu, encoded %llu, processed %llu, sink requests %lu, queued %lu\n",
                  stats.qwNumSamplesReceived, stats.qwNumSamplesEncoded,
                  stats.qwNumSamplesProcessed, stats.dwNumOutstandingSinkSampleRequests,
                  stats.dwAverageSampleRateReceived);
    }
    for (const std::string& step : Inspect(writer_.get(), stream_).chain) {
      std::printf("      %s\n", step.c_str());
    }
  }

  ~TextureEncoder() override { writer_ = nullptr; }

 private:
  winrt::com_ptr<ID3D11Device> device_;
  bool nv12_;
  TexturePool pool_;  // Before |writer_|: outlives it.
  winrt::com_ptr<ID3D11DeviceContext> context_;
  std::unique_ptr<GpuNv12Converter> converter_;
  winrt::com_ptr<IMFDXGIDeviceManager> manager_;
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD stream_ = 0;
};

// Software encoder fed NV12 read back from the GPU.
class Nv12ReadbackEncoder final : public SpikeEncoder {
 public:
  Nv12ReadbackEncoder(winrt::com_ptr<ID3D11Device> device, const std::wstring& path)
      : device_(std::move(device)), converter_(device_.get()) {
    device_->GetImmediateContext(context_.put());
    nv12_ = CreateTexture(device_.get(), DXGI_FORMAT_NV12,
                          D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    staging_ = CreateTexture(device_.get(), DXGI_FORMAT_NV12, 0, D3D11_USAGE_STAGING,
                             D3D11_CPU_ACCESS_READ);
    writer_ = CreateWriter(path, MFVideoFormat_NV12, /*hardware=*/false, nullptr, &stream_);
  }

  void Write(ID3D11Texture2D* frame, int64_t time, int64_t duration) override {
    converter_.Convert(frame, nv12_.get());
    context_->CopyResource(staging_.get(), nv12_.get());
    const DWORD size = kWidth * kHeight * 3 / 2;
    winrt::com_ptr<IMFMediaBuffer> buffer;
    Check(MFCreateMemoryBuffer(size, buffer.put()), "buffer");
    BYTE* out = nullptr;
    Check(buffer->Lock(&out, nullptr, nullptr), "lock");
    D3D11_MAPPED_SUBRESOURCE mapped{};
    HRESULT hr = context_->Map(staging_.get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (SUCCEEDED(hr)) {
      const auto* in = static_cast<const BYTE*>(mapped.pData);
      // Y plane, then the interleaved UV plane, both with the same pitch.
      hr = MFCopyImage(out, kWidth, in, mapped.RowPitch, kWidth, kHeight);
      if (SUCCEEDED(hr)) {
        hr = MFCopyImage(out + kWidth * kHeight, kWidth, in + mapped.RowPitch * kHeight,
                         mapped.RowPitch, kWidth, kHeight / 2);
      }
      context_->Unmap(staging_.get(), 0);
    }
    buffer->Unlock();
    Check(hr, "read NV12");
    Check(buffer->SetCurrentLength(size), "length");
    winrt::com_ptr<IMFSample> sample;
    Check(MFCreateSample(sample.put()), "sample");
    Check(sample->AddBuffer(buffer.get()), "add buffer");
    Check(sample->SetSampleTime(time), "time");
    Check(sample->SetSampleDuration(duration), "duration");
    Check(writer_->WriteSample(stream_, sample.get()), "write sample");
  }

  void Finalize() override { Check(writer_->Finalize(), "finalize"); }
  EncoderInfo info() override { return Inspect(writer_.get(), stream_); }

 private:
  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
  GpuNv12Converter converter_;
  winrt::com_ptr<ID3D11Texture2D> nv12_;
  winrt::com_ptr<ID3D11Texture2D> staging_;
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD stream_ = 0;
};

winrt::com_ptr<IMFTransform> CreateHardwareMft(ID3D11Device* device) {
  MFT_REGISTER_TYPE_INFO output{MFMediaType_Video, MFVideoFormat_H264};
  IMFActivate** activates = nullptr;
  UINT32 found = 0;
  Check(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
                  nullptr, &output, &activates, &found),
        "MFTEnumEx");
  if (found == 0) throw RecorderErrorException(ErrorCode::kEncoderUnavailable, "no hardware MFT");
  winrt::com_ptr<IMFTransform> mft;
  HRESULT hr = activates[0]->ActivateObject(IID_PPV_ARGS(mft.put()));
  for (UINT32 i = 0; i < found; ++i) activates[i]->Release();
  CoTaskMemFree(activates);
  Check(hr, "activate");
  winrt::com_ptr<IMFAttributes> attributes;
  Check(mft->GetAttributes(attributes.put()), "attributes");
  Check(attributes->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE), "unlock");
  Check(mft->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,
                            reinterpret_cast<ULONG_PTR>(SharedManager(device).get())),
        "set manager");
  winrt::com_ptr<IMFMediaType> out;
  Check(MFCreateMediaType(out.put()), "type");
  Check(SetVideoType(out.get(), MFVideoFormat_H264), "h264");
  Check(out->SetUINT32(MF_MT_AVG_BITRATE, kBitrate), "bitrate");
  Check(mft->SetOutputType(0, out.get(), 0), "output type");
  winrt::com_ptr<IMFMediaType> in;
  Check(MFCreateMediaType(in.put()), "type");
  Check(SetVideoType(in.get(), MFVideoFormat_NV12), "nv12");
  Check(mft->SetInputType(0, in.get(), 0), "input type");
  return mft;
}

// Our own driver of the async hardware MFT (NV12 textures in), with the Sink
// Writer only muxing the finished H.264 into MP4 (no transform of its own).
class MftMuxEncoder final : public SpikeEncoder {
 public:
  MftMuxEncoder(winrt::com_ptr<ID3D11Device> device, const std::wstring& path)
      : device_(std::move(device)),
        pool_(device_.get(), DXGI_FORMAT_NV12, 8),
        converter_(device_.get()),
        mft_(CreateHardwareMft(device_.get())) {
    events_ = mft_.as<IMFMediaEventGenerator>();
    MFT_OUTPUT_STREAM_INFO info{};
    Check(mft_->GetOutputStreamInfo(0, &info), "output info");
    provides_ = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                                 MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    output_size_ = std::max<DWORD>(info.cbSize, 4 << 20);

    winrt::com_ptr<IMFAttributes> attributes;
    Check(MFCreateAttributes(attributes.put(), 1), "attributes");
    Check(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4),
          "container");
    Check(MFCreateSinkWriterFromURL(path.c_str(), nullptr, attributes.get(), writer_.put()),
          "sink writer");
    winrt::com_ptr<IMFMediaType> type;
    Check(mft_->GetOutputCurrentType(0, type.put()), "current output type");
    Check(writer_->AddStream(type.get(), &stream_), "add stream");
    Check(writer_->SetInputMediaType(stream_, type.get(), nullptr), "passthrough type");
    Check(writer_->BeginWriting(), "begin writing");
    Check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "begin");
    Check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "start");
  }

  void Write(ID3D11Texture2D* frame, int64_t time, int64_t duration) override {
    const size_t slot = pool_.Acquire();
    converter_.Convert(frame, pool_.texture(slot));
    auto sample = pool_.Sample(slot, time, duration);
    // Pump events until the MFT asks for input.
    while (!Pump(/*want_input=*/true)) {
    }
    Check(mft_->ProcessInput(0, sample.get(), 0), "ProcessInput");
  }

  void Finalize() override {
    while (!Pump(true)) {
    }
    Check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0), "end of stream");
    Check(mft_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "drain");
    while (!Pump(false)) {
    }
    Check(mft_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0), "end streaming");
    Check(writer_->Finalize(), "finalize");
  }

  EncoderInfo info() override {
    EncoderInfo info;
    info.hardware = true;
    winrt::com_ptr<IMFAttributes> attributes;
    wchar_t name[256] = L"?";
    if (SUCCEEDED(mft_->GetAttributes(attributes.put()))) {
      attributes->GetString(MFT_FRIENDLY_NAME_Attribute, name, 256, nullptr);
      info.d3d11_aware = MFGetAttributeUINT32(attributes.get(), MF_SA_D3D11_AWARE, FALSE) != 0;
    }
    info.name = Narrow(name) + " (own driver, Sink Writer muxes)";
    return info;
  }
  int pool_waits() const override { return pool_.waits(); }

 private:
  // Handles one MFT event. Returns true on NeedInput (if |want_input|) or on
  // DrainComplete (otherwise).
  bool Pump(bool want_input) {
    winrt::com_ptr<IMFMediaEvent> event;
    Check(events_->GetEvent(0, event.put()), "event");
    MediaEventType type = MEUnknown;
    Check(event->GetType(&type), "event type");
    if (type == METransformNeedInput) {
      if (want_input) return true;
      return false;  // Draining: no more input.
    }
    if (type == METransformHaveOutput) {
      MFT_OUTPUT_DATA_BUFFER output{};
      winrt::com_ptr<IMFSample> own;
      if (!provides_) {
        winrt::com_ptr<IMFMediaBuffer> buffer;
        Check(MFCreateMemoryBuffer(output_size_, buffer.put()), "out");
        Check(MFCreateSample(own.put()), "out sample");
        Check(own->AddBuffer(buffer.get()), "add out");
        output.pSample = own.get();
      }
      DWORD status = 0;
      const HRESULT hr = mft_->ProcessOutput(0, 1, &output, &status);
      winrt::com_ptr<IMFSample> result;
      if (provides_) {
        result.attach(output.pSample);
      } else {
        result = own;
      }
      if (output.pEvents) output.pEvents->Release();
      Check(hr, "ProcessOutput");
      Check(writer_->WriteSample(stream_, result.get()), "write sample");
      return false;
    }
    return !want_input && type == METransformDrainComplete;
  }

  winrt::com_ptr<ID3D11Device> device_;
  TexturePool pool_;
  GpuNv12Converter converter_;
  winrt::com_ptr<IMFTransform> mft_;
  winrt::com_ptr<IMFMediaEventGenerator> events_;
  winrt::com_ptr<IMFSinkWriter> writer_;
  DWORD stream_ = 0;
  bool provides_ = false;
  DWORD output_size_ = 0;
};

enum class Kind { kProductionSoftware, kProductionHardware, kNv12Readback, kTextureBgra, kTextureNv12, kOwnMftMux };

const char* NameOf(Kind kind) {
  switch (kind) {
    case Kind::kProductionSoftware: return "today, software (BGRA via memory)";
    case Kind::kProductionHardware: return "today, hardware (BGRA via memory)";
    case Kind::kNv12Readback: return "software, NV12 via memory";
    case Kind::kTextureBgra: return "hardware, BGRA textures (zero copy)";
    case Kind::kTextureNv12: return "hardware, NV12 textures (zero copy)";
    case Kind::kOwnMftMux: return "hardware, NV12 textures, own MFT driver";
  }
  return "?";
}

std::unique_ptr<SpikeEncoder> Create(Kind kind, winrt::com_ptr<ID3D11Device> device,
                                     const std::wstring& path) {
  switch (kind) {
    case Kind::kProductionSoftware:
      return std::make_unique<ProductionEncoder>(device, false, path);
    case Kind::kProductionHardware:
      return std::make_unique<ProductionEncoder>(device, true, path);
    case Kind::kNv12Readback:
      return std::make_unique<Nv12ReadbackEncoder>(device, path);
    case Kind::kTextureBgra:
      return std::make_unique<TextureEncoder>(device, false, path);
    case Kind::kTextureNv12:
      return std::make_unique<TextureEncoder>(device, true, path);
    case Kind::kOwnMftMux:
      return std::make_unique<MftMuxEncoder>(device, path);
  }
  return nullptr;
}

double ProcessCpuSeconds() {
  FILETIME created, exited, kernel, user;
  GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
  auto seconds = [](FILETIME t) {
    return (static_cast<uint64_t>(t.dwHighDateTime) << 32 | t.dwLowDateTime) / 1e7;
  };
  return seconds(kernel) + seconds(user);
}

DWORD Handles() {
  DWORD count = 0;
  GetProcessHandleCount(GetCurrentProcess(), &count);
  return count;
}

struct RunResult {
  EncoderInfo info;
  double cpu_percent = 0;  // Of one core, over the recording.
  int pool_waits = 0;
};

// Encodes |frames| frames. With |paced| they are written in real time at kFps.
RunResult Encode(Kind kind, ID3D11Device* raw_device, const std::wstring& path, int frames,
              bool paced) {
  winrt::com_ptr<ID3D11Device> device;
  device.copy_from(raw_device);
  FrameSource source(raw_device);
  RunResult result;
  const double cpu_before = ProcessCpuSeconds();
  const auto start = std::chrono::steady_clock::now();
  {
    auto encoder = Create(kind, device, path);
    for (int i = 0; i < frames; ++i) {
      if (paced) {
        std::this_thread::sleep_until(start + std::chrono::microseconds(i * 1'000'000LL / kFps));
      }
      const int64_t time = int64_t{i} * 10'000'000 / kFps;
      const int64_t next = int64_t{i + 1} * 10'000'000 / kFps;
      try {
        encoder->Write(source.Render(i), time, next - time);
      } catch (const RecorderErrorException& e) {
        std::printf("      failed at frame %d: %s\n", i, e.error().message.c_str());
        encoder->Diagnose();
        throw;
      }
    }
    result.info = encoder->info();
    encoder->Finalize();
    result.pool_waits = encoder->pool_waits();
  }
  const double wall =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  result.cpu_percent = (ProcessCpuSeconds() - cpu_before) / wall * 100;
  return result;
}

struct ColorCheck {
  int worst = 0;       // Largest red difference at the best frame shift.
  int shift = 0;       // Decoded frame N shows source frame N + shift.
  size_t decoded = 0;
};

// Compares the decoded red values with the source, allowing the picture to
// lag or lead by up to 2 frames (that is a timestamp question, not a color one).
ColorCheck CheckColors(const std::wstring& path) {
  const std::vector<VideoFrameSample> decoded = ReadCenterRed(path);
  ColorCheck best{1000, 0, decoded.size()};
  for (int shift = -2; shift <= 2; ++shift) {
    int worst = 0;
    for (const VideoFrameSample& frame : decoded) {
      const int64_t index = (frame.time_hns * kFps + 5'000'000) / 10'000'000 + shift;
      if (index < 0) continue;
      worst = std::max(worst, std::abs(int{frame.center_red} - int{RedOf(index)}));
    }
    if (worst < best.worst) {
      best.worst = worst;
      best.shift = shift;
    }
  }
  return best;
}

class ZeroCopySpikeBasics : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    EnsureMediaFoundationStarted();
    device_ = CreateD3D11Device();
  }
  winrt::com_ptr<ID3D11Device> device_;
};

class ZeroCopySpike : public ::testing::TestWithParam<Kind> {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    EnsureMediaFoundationStarted();
    device_ = CreateD3D11Device();
  }
  winrt::com_ptr<ID3D11Device> device_;
};

}  // namespace

// Creates and destroys the hardware H.264 MFT |count| times. |stage|:
// 0 activate only, 1 + D3D manager, 2 + media types, 3 + one encoded frame.
void CycleHardwareMft(ID3D11Device* device, int count, int stage) {
  for (int n = 0; n < count; ++n) {
    MFT_REGISTER_TYPE_INFO output{MFMediaType_Video, MFVideoFormat_H264};
    IMFActivate** activates = nullptr;
    UINT32 found = 0;
    Check(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
                    nullptr, &output, &activates, &found),
          "MFTEnumEx");
    if (found == 0) throw RecorderErrorException(ErrorCode::kEncoderUnavailable, "no hardware MFT");
    winrt::com_ptr<IMFActivate> activate;
    activate.copy_from(activates[0]);
    for (UINT32 i = 0; i < found; ++i) activates[i]->Release();
    CoTaskMemFree(activates);
    {
      winrt::com_ptr<IMFTransform> mft;
      Check(activate->ActivateObject(IID_PPV_ARGS(mft.put())), "activate");
      winrt::com_ptr<IMFAttributes> attributes;
      Check(mft->GetAttributes(attributes.put()), "attributes");
      Check(attributes->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE), "unlock");
      winrt::com_ptr<IMFDXGIDeviceManager> manager;
      if (stage >= 1) {
        manager = SharedManager(device);
        Check(mft->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,
                                  reinterpret_cast<ULONG_PTR>(manager.get())),
              "set manager");
      }
      if (stage >= 2) {
        winrt::com_ptr<IMFMediaType> out;
        Check(MFCreateMediaType(out.put()), "type");
        Check(SetVideoType(out.get(), MFVideoFormat_H264), "h264");
        Check(out->SetUINT32(MF_MT_AVG_BITRATE, kBitrate), "bitrate");
        Check(mft->SetOutputType(0, out.get(), 0), "output type");
        winrt::com_ptr<IMFMediaType> in;
        Check(MFCreateMediaType(in.put()), "type");
        Check(SetVideoType(in.get(), MFVideoFormat_NV12), "nv12");
        Check(mft->SetInputType(0, in.get(), 0), "input type");
      }
      if (stage >= 3) {
        Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "begin");
        Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "start");
        Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0), "end");
        Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0), "end streaming");
      }
      if (stage >= 1) mft->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER, 0);
    }
    if (stage < 4) activate->ShutdownObject();
  }
}

TEST_F(ZeroCopySpikeBasics, DISABLED_MftHandlesPerInstance) {
  for (int stage = 0; stage <= 4; ++stage) {
    CycleHardwareMft(device_.get(), 5, stage);
    const DWORD before = Handles();
    CycleHardwareMft(device_.get(), 40, stage);
    const long growth = static_cast<long>(Handles()) - static_cast<long>(before);
    std::printf("  stage %d (0 activate, 1 +D3D manager, 2 +types, 3 +streaming, 4 no ShutdownObject): %+ld handles "
                "over 40 (%.1f each)\n",
                stage, growth, growth / 40.0);
  }
}

// Encodes |frames| NV12 texture frames through the async MFT and drains it.
// Returns the number of encoded samples.
int EncodeWithMft(IMFTransform* mft, ID3D11Device* device, int frames) {
  FrameSource source(device);
  GpuNv12Converter converter(device);
  auto nv12 = CreateTexture(device, DXGI_FORMAT_NV12,
                            D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
  winrt::com_ptr<IMFTransform> owned;
  owned.copy_from(mft);
  auto events = owned.as<IMFMediaEventGenerator>();
  MFT_OUTPUT_STREAM_INFO info{};
  Check(mft->GetOutputStreamInfo(0, &info), "output info");
  const bool provides = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                                         MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
  Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "begin");
  Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "start");
  int sent = 0;
  int encoded = 0;
  bool draining = false;
  while (true) {
    winrt::com_ptr<IMFMediaEvent> event;
    Check(events->GetEvent(0, event.put()), "event");
    MediaEventType type = MEUnknown;
    Check(event->GetType(&type), "event type");
    if (type == METransformNeedInput) {
      if (sent < frames) {
        converter.Convert(source.Render(sent), nv12.get());
        winrt::com_ptr<IMFMediaBuffer> buffer;
        Check(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D), nv12.get(), 0, FALSE,
                                        buffer.put()),
              "buffer");
        DWORD length = 0;
        Check(buffer.as<IMF2DBuffer>()->GetContiguousLength(&length), "length");
        Check(buffer->SetCurrentLength(length), "set length");
        winrt::com_ptr<IMFSample> sample;
        Check(MFCreateSample(sample.put()), "sample");
        Check(sample->AddBuffer(buffer.get()), "add");
        Check(sample->SetSampleTime(int64_t{sent} * 10'000'000 / kFps), "time");
        Check(sample->SetSampleDuration(10'000'000 / kFps), "duration");
        Check(mft->ProcessInput(0, sample.get(), 0), "ProcessInput");
        ++sent;
      } else if (!draining) {
        draining = true;
        Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0), "end of stream");
        Check(mft->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "drain");
      }
    } else if (type == METransformHaveOutput) {
      MFT_OUTPUT_DATA_BUFFER output{};
      winrt::com_ptr<IMFSample> own;
      if (!provides) {
        winrt::com_ptr<IMFMediaBuffer> buffer;
        Check(MFCreateMemoryBuffer(std::max<DWORD>(info.cbSize, 4 << 20), buffer.put()), "out");
        Check(MFCreateSample(own.put()), "out sample");
        Check(own->AddBuffer(buffer.get()), "add out");
        output.pSample = own.get();
      }
      DWORD status = 0;
      const HRESULT hr = mft->ProcessOutput(0, 1, &output, &status);
      if (provides && output.pSample) output.pSample->Release();
      if (output.pEvents) output.pEvents->Release();
      if (hr == MF_E_TRANSFORM_STREAM_CHANGE) continue;  // Not expected with fixed types.
      Check(hr, "ProcessOutput");
      ++encoded;
    } else if (type == METransformDrainComplete) {
      break;
    }
  }
  Check(mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0), "end streaming");
  return encoded;
}

TEST_F(ZeroCopySpikeBasics, DISABLED_RawMftHandles) {
  std::printf("  a new MFT per recording:\n");
  for (int i = 0; i < 5; ++i) EncodeWithMft(CreateHardwareMft(device_.get()).get(), device_.get(), 10);
  DWORD before = Handles();
  int encoded = 0;
  for (int i = 0; i < 40; ++i) {
    encoded += EncodeWithMft(CreateHardwareMft(device_.get()).get(), device_.get(), 10);
  }
  long growth = static_cast<long>(Handles()) - static_cast<long>(before);
  std::printf("    %+ld handles over 40 (%.1f each), %d frames encoded\n", growth, growth / 40.0,
              encoded);

  std::printf("  one MFT for every recording:\n");
  auto mft = CreateHardwareMft(device_.get());
  for (int i = 0; i < 5; ++i) EncodeWithMft(mft.get(), device_.get(), 10);
  before = Handles();
  encoded = 0;
  for (int i = 0; i < 40; ++i) encoded += EncodeWithMft(mft.get(), device_.get(), 10);
  growth = static_cast<long>(Handles()) - static_cast<long>(before);
  std::printf("    %+ld handles over 40 (%.1f each), %d frames encoded\n", growth, growth / 40.0,
              encoded);
}

// The pool gets a texture back once the last reference to its sample is gone.
// A DXGI surface buffer that outlives its sample keeps the sample alive, so
// the allocator callback never runs: the pool creates a buffer per sample.
TEST_F(ZeroCopySpikeBasics, DISABLED_TrackedSampleReturnsTexture) {
  TexturePool pool(device_.get(), DXGI_FORMAT_NV12, 1);
  const size_t slot = pool.Acquire();
  { auto sample = pool.Sample(slot, 0, 1); }
  Sleep(100);
  EXPECT_EQ(pool.Acquire(), slot);

  auto texture = CreateTexture(device_.get(), DXGI_FORMAT_NV12, D3D11_BIND_RENDER_TARGET);
  winrt::com_ptr<IMFMediaBuffer> kept;
  Check(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D), texture.get(), 0, FALSE, kept.put()),
        "DXGI surface buffer");
  const int before = released.load();
  {
    winrt::com_ptr<IMFTrackedSample> tracked;
    Check(MFCreateTrackedSample(tracked.put()), "tracked sample");
    Check(tracked.as<IMFSample>()->AddBuffer(kept.get()), "add buffer");
    auto callback = winrt::make<SlotRelease>(std::make_shared<std::atomic<bool>>(true));
    Check(tracked->SetAllocator(callback.get(), nullptr), "allocator");
  }
  Sleep(100);
  std::printf("  callbacks with a kept DXGI buffer: %d (0 = the buffer holds the sample)\n",
              released.load() - before);
}

// 3 s at 1080p60 in real time: encoder chosen, CPU, colors.
TEST_P(ZeroCopySpike, DISABLED_Report) {
  TempFile file(L"zero_copy_spike.mp4");
  RunResult result;
  try {
    result = Encode(GetParam(), device_.get(), file.path(), 180, /*paced=*/true);
  } catch (const RecorderErrorException& e) {
    std::printf("  %-40s FAILED: %s\n", NameOf(GetParam()), e.error().message.c_str());
    FAIL() << e.error().message;
  }
  const ColorCheck colors = CheckColors(file.path());
  std::printf("  %-40s CPU %5.1f%% | %s | %s | D3D11-aware %s | pool waits %d\n",
              NameOf(GetParam()), result.cpu_percent, result.info.hardware ? "HW" : "SW",
              result.info.name.c_str(), result.info.d3d11_aware ? "yes" : "no",
              result.pool_waits);
  for (const std::string& step : result.info.chain) std::printf("      %s\n", step.c_str());
  std::printf("      decoded %zu of 180 frames, worst red error %d, picture shift %+d frames\n",
              colors.decoded, colors.worst, colors.shift);
  EXPECT_GE(colors.decoded, 170u);
  EXPECT_LE(colors.worst, 12) << "Colors are off: wrong color matrix or range?";
}

// OS handles per recording: 5 to warm up, then 40 short recordings unpaced.
TEST_P(ZeroCopySpike, DISABLED_HandlesPerRecording) {
  TempFile file(L"zero_copy_leak.mp4");
  for (int i = 0; i < 5; ++i) Encode(GetParam(), device_.get(), file.path(), 10, false);
  const DWORD before = Handles();
  wchar_t count[16] = L"40";
  GetEnvironmentVariableW(L"DSR_SPIKE_RECORDINGS", count, 16);
  const int kRecordings = _wtoi(count);
  for (int i = 0; i < kRecordings; ++i) Encode(GetParam(), device_.get(), file.path(), 10, false);
  const long growth = static_cast<long>(Handles()) - static_cast<long>(before);
  std::printf("  %-40s %+ld handles over %d recordings (%.1f per recording)\n",
              NameOf(GetParam()), growth, kRecordings, growth / double(kRecordings));
}

INSTANTIATE_TEST_SUITE_P(Variants, ZeroCopySpike,
                         ::testing::Values(Kind::kProductionSoftware, Kind::kProductionHardware,
                                           Kind::kNv12Readback, Kind::kTextureBgra,
                                           Kind::kTextureNv12, Kind::kOwnMftMux));

}  // namespace test
}  // namespace desktop_screen_recorder
