#include "hardware_h264_encoder.h"

#include <codecapi.h>
#include <mferror.h>
#include <strmif.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>

#include "hresult_errors.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// How long the encoder may take to ask for input or produce output before
// the recording fails instead of hanging.
constexpr auto kEventTimeout = std::chrono::seconds(5);

HRESULT SetVideoType(IMFMediaType* type, const GUID& subtype, const HardwareH264Config& config) {
  HRESULT hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
  if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, subtype);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
  if (SUCCEEDED(hr)) hr = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, config.width, config.height);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, config.fps, 1);
  if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
  // How the NV12 frames are converted on the GPU; on the H.264 type it is
  // also written to the stream for players.
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
  if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
  return hr;
}

// Best effort: encoders that do not support a setting keep their default.
void SetCodecValue(ICodecAPI* codec, const GUID& setting, UINT32 value) {
  VARIANT variant{};
  variant.vt = VT_UI4;
  variant.ulVal = value;
  codec->SetValue(&setting, &variant);
}

}  // namespace

// Receives the MFT's events (BeginGetEvent) and hands them to the encoding
// thread. Re-arms itself after every event until the MFT shuts down.
class HardwareH264Encoder::EventQueue
    : public winrt::implements<EventQueue, IMFAsyncCallback> {
 public:
  explicit EventQueue(winrt::com_ptr<IMFMediaEventGenerator> generator)
      : generator_(std::move(generator)) {}

  // Throws RecorderErrorException(kEncoderUnavailable).
  void Start() {
    CheckHresult(generator_->BeginGetEvent(this, nullptr), ErrorCode::kEncoderUnavailable,
                 "Failed to listen to the hardware encoder");
  }

  // Stops listening; the MFT's shutdown completes the pending request.
  void Stop() {
    std::lock_guard lock(mutex_);
    generator_ = nullptr;
  }

  // The next event, waiting up to |timeout|.
  // Throws RecorderErrorException(kRecordingFailed).
  winrt::com_ptr<IMFMediaEvent> Next(std::chrono::milliseconds timeout) {
    std::unique_lock lock(mutex_);
    if (!ready_.wait_for(lock, timeout, [this] { return !events_.empty() || FAILED(error_); })) {
      throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                   "The hardware encoder stopped responding.");
    }
    if (events_.empty()) {
      throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                   DescribeHresult("The hardware encoder failed", error_), error_);
    }
    winrt::com_ptr<IMFMediaEvent> event = std::move(events_.front());
    events_.pop_front();
    return event;
  }

  HRESULT __stdcall GetParameters(DWORD*, DWORD*) noexcept override { return E_NOTIMPL; }

  HRESULT __stdcall Invoke(IMFAsyncResult* result) noexcept override {
    winrt::com_ptr<IMFMediaEventGenerator> generator;
    {
      std::lock_guard lock(mutex_);
      generator = generator_;
    }
    if (!generator) return S_OK;  // Stopped.
    // Not under the lock: the MFT may call back while we ask for the next event.
    winrt::com_ptr<IMFMediaEvent> event;
    HRESULT hr = generator->EndGetEvent(result, event.put());
    if (SUCCEEDED(hr)) {
      std::lock_guard lock(mutex_);
      events_.push_back(std::move(event));
      ready_.notify_all();
    }
    if (SUCCEEDED(hr)) hr = generator->BeginGetEvent(this, nullptr);
    if (FAILED(hr)) {
      std::lock_guard lock(mutex_);
      error_ = hr;
      generator_ = nullptr;  // Breaks the reference cycle with the MFT.
      ready_.notify_all();
    }
    return S_OK;
  }

 private:
  std::mutex mutex_;
  std::condition_variable ready_;
  winrt::com_ptr<IMFMediaEventGenerator> generator_;
  std::deque<winrt::com_ptr<IMFMediaEvent>> events_;
  HRESULT error_ = S_OK;
};

HardwareH264Encoder::HardwareH264Encoder(IMFDXGIDeviceManager* device_manager,
                                         const HardwareH264Config& config) {
  MFT_REGISTER_TYPE_INFO output{MFMediaType_Video, MFVideoFormat_H264};
  IMFActivate** activates = nullptr;
  UINT32 count = 0;
  CheckHresult(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                         MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, nullptr, &output,
                         &activates, &count),
               ErrorCode::kEncoderUnavailable, "Failed to list hardware H.264 encoders");
  bool found = false;
  for (UINT32 i = 0; i < count; ++i) {
    if (!found) found = TryActivate(activates[i], device_manager, config);
    activates[i]->Release();
  }
  CoTaskMemFree(activates);
  if (!found) {
    throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                 "No hardware H.264 encoder takes GPU frames of this size.");
  }
}

HardwareH264Encoder::~HardwareH264Encoder() { Shutdown(); }

bool HardwareH264Encoder::TryActivate(IMFActivate* activate, IMFDXGIDeviceManager* device_manager,
                                      const HardwareH264Config& config) {
  winrt::com_ptr<IMFTransform> transform;
  if (FAILED(activate->ActivateObject(IID_PPV_ARGS(transform.put())))) return false;
  activate_.copy_from(activate);
  transform_ = transform;
  try {
    winrt::com_ptr<IMFAttributes> attributes;
    CheckHresult(transform->GetAttributes(attributes.put()), ErrorCode::kEncoderUnavailable,
                 "No encoder attributes");
    if (!MFGetAttributeUINT32(attributes.get(), MF_TRANSFORM_ASYNC, FALSE) ||
        !MFGetAttributeUINT32(attributes.get(), MF_SA_D3D11_AWARE, FALSE)) {
      throw RecorderErrorException(ErrorCode::kEncoderUnavailable, "Not an async D3D11 encoder");
    }
    CheckHresult(attributes->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE),
                 ErrorCode::kEncoderUnavailable, "Failed to unlock the encoder");
    CheckHresult(transform->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,
                                           reinterpret_cast<ULONG_PTR>(device_manager)),
                 ErrorCode::kEncoderUnavailable, "The encoder does not take our GPU");

    if (auto codec = transform.try_as<ICodecAPI>()) {
      SetCodecValue(codec.get(), CODECAPI_AVEncCommonRateControlMode,
                    eAVEncCommonRateControlMode_CBR);
      SetCodecValue(codec.get(), CODECAPI_AVEncCommonMeanBitRate, config.bitrate);
      SetCodecValue(codec.get(), CODECAPI_AVEncMPVGOPSize, config.fps * 2);  // A key frame each 2 s.
    }

    winrt::com_ptr<IMFMediaType> output;
    CheckHresult(MFCreateMediaType(output.put()), ErrorCode::kEncoderUnavailable, "Output type");
    CheckHresult(SetVideoType(output.get(), MFVideoFormat_H264, config),
                 ErrorCode::kEncoderUnavailable, "Output type");
    CheckHresult(output->SetUINT32(MF_MT_AVG_BITRATE, config.bitrate),
                 ErrorCode::kEncoderUnavailable, "Bitrate");
    CheckHresult(output->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main),
                 ErrorCode::kEncoderUnavailable, "Profile");
    CheckHresult(transform->SetOutputType(0, output.get(), 0), ErrorCode::kEncoderUnavailable,
                 "The encoder does not take the H.264 type");
    winrt::com_ptr<IMFMediaType> input;
    CheckHresult(MFCreateMediaType(input.put()), ErrorCode::kEncoderUnavailable, "Input type");
    CheckHresult(SetVideoType(input.get(), MFVideoFormat_NV12, config),
                 ErrorCode::kEncoderUnavailable, "Input type");
    CheckHresult(transform->SetInputType(0, input.get(), 0), ErrorCode::kEncoderUnavailable,
                 "The encoder does not take NV12");

    MFT_OUTPUT_STREAM_INFO info{};
    CheckHresult(transform->GetOutputStreamInfo(0, &info), ErrorCode::kEncoderUnavailable,
                 "Output stream info");
    provides_samples_ = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES |
                                         MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    // An encoded frame is far smaller than the raw one.
    output_buffer_size_ = std::max<DWORD>(info.cbSize, config.width * config.height);

    wchar_t name[256] = {};
    if (SUCCEEDED(activate->GetString(MFT_FRIENDLY_NAME_Attribute, name, 256, nullptr))) {
      name_ = name;
    }

    events_ = winrt::make_self<EventQueue>(transform.as<IMFMediaEventGenerator>());
    events_->Start();
    CheckHresult(transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0),
                 ErrorCode::kEncoderUnavailable, "Failed to start the encoder");
    CheckHresult(transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0),
                 ErrorCode::kEncoderUnavailable, "Failed to start the encoder");
    streaming_ = true;
    return true;
  } catch (...) {
    Shutdown();  // Try the next encoder.
    return false;
  }
}

void HardwareH264Encoder::Shutdown() {
  if (!transform_) return;
  if (streaming_) transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
  streaming_ = false;
  if (events_) events_->Stop();
  transform_->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER, 0);
  // Async MFTs must be shut down; this also ends the pending event request.
  if (auto shutdown = transform_.try_as<IMFShutdown>()) shutdown->Shutdown();
  transform_ = nullptr;
  events_ = nullptr;
  if (activate_) activate_->ShutdownObject();
  activate_ = nullptr;
  pending_input_requests_ = 0;
}

winrt::com_ptr<IMFMediaType> HardwareH264Encoder::OutputType() const {
  winrt::com_ptr<IMFMediaType> type;
  CheckHresult(transform_->GetOutputCurrentType(0, type.put()), ErrorCode::kEncoderUnavailable,
               "Failed to get the H.264 output type");
  return type;
}

void HardwareH264Encoder::Encode(IMFSample* input, const OutputHandler& on_output) {
  if (pending_input_requests_ == 0) WaitFor(METransformNeedInput, on_output);
  --pending_input_requests_;
  CheckHresult(transform_->ProcessInput(0, input, 0), ErrorCode::kRecordingFailed,
               "The hardware encoder did not take a frame");
}

void HardwareH264Encoder::Drain(const OutputHandler& on_output) {
  CheckHresult(transform_->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0),
               ErrorCode::kRecordingFailed, "Failed to end the H.264 stream");
  CheckHresult(transform_->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0),
               ErrorCode::kRecordingFailed, "Failed to drain the hardware encoder");
  WaitFor(METransformDrainComplete, on_output);
}

void HardwareH264Encoder::WaitFor(MediaEventType wanted, const OutputHandler& on_output) {
  while (true) {
    winrt::com_ptr<IMFMediaEvent> event = events_->Next(kEventTimeout);
    MediaEventType type = MEUnknown;
    HRESULT status = S_OK;
    CheckHresult(event->GetType(&type), ErrorCode::kRecordingFailed, "Bad encoder event");
    event->GetStatus(&status);
    if (FAILED(status)) {
      throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                   DescribeHresult("The hardware encoder failed", status), status);
    }
    if (type == METransformHaveOutput) {
      ProcessOutput(on_output);
    } else if (type == METransformNeedInput) {
      ++pending_input_requests_;
    }
    if (type == wanted) return;
  }
}

void HardwareH264Encoder::ProcessOutput(const OutputHandler& on_output) {
  MFT_OUTPUT_DATA_BUFFER output{};
  winrt::com_ptr<IMFSample> own;
  if (!provides_samples_) {
    winrt::com_ptr<IMFMediaBuffer> buffer;
    CheckHresult(MFCreateMemoryBuffer(output_buffer_size_, buffer.put()),
                 ErrorCode::kRecordingFailed, "Failed to allocate an H.264 buffer");
    CheckHresult(MFCreateSample(own.put()), ErrorCode::kRecordingFailed,
                 "Failed to create an H.264 sample");
    CheckHresult(own->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
                 "Failed to create an H.264 sample");
    output.pSample = own.get();
  }
  DWORD status = 0;
  const HRESULT hr = transform_->ProcessOutput(0, 1, &output, &status);
  winrt::com_ptr<IMFSample> sample;
  if (provides_samples_) {
    sample.attach(output.pSample);  // We own the MFT's sample.
  } else {
    sample = own;
  }
  if (output.pEvents) output.pEvents->Release();
  CheckHresult(hr, ErrorCode::kRecordingFailed, "The hardware encoder failed to output a frame");
  if (sample) on_output(sample.get());
}

}  // namespace desktop_screen_recorder
