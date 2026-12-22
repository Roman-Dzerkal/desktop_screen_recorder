#include "wasapi_loopback_source.h"

#include <windows.h>
#include <unknwn.h>
#include <audioclient.h>
#include <mmdeviceapi.h>

#include <winrt/base.h>

#include <cstdio>
#include <future>
#include <memory>
#include <optional>
#include <string>

#include "media_clock.h"

namespace desktop_screen_recorder {

namespace {

constexpr DWORD kPollMs = 10;
constexpr DWORD kReopenMs = 200;
constexpr REFERENCE_TIME kBufferHns = 2'000'000;  // 200 ms.

// An active loopback stream of the default output device.
struct LoopbackStream {
  winrt::com_ptr<IAudioClient> client;
  winrt::com_ptr<IAudioCaptureClient> capture;
};

// Opens the default output device. Returns the failure as an HRESULT.
HRESULT Open(const AudioFormat& format, LoopbackStream* stream) {
  winrt::com_ptr<IMMDeviceEnumerator> enumerator;
  HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(enumerator.put()));
  winrt::com_ptr<IMMDevice> device;
  if (SUCCEEDED(hr)) hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.put());
  winrt::com_ptr<IAudioClient> client;
  if (SUCCEEDED(hr)) {
    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client.put_void());
  }
  if (SUCCEEDED(hr)) {
    WAVEFORMATEX wave{};
    wave.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wave.nChannels = static_cast<WORD>(format.channels);
    wave.nSamplesPerSec = format.sample_rate;
    wave.wBitsPerSample = 32;
    wave.nBlockAlign = static_cast<WORD>(format.channels * 4);
    wave.nAvgBytesPerSec = format.sample_rate * wave.nBlockAlign;
    // Windows converts the device's mix format (rate, channels, sample type).
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                            AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                            kBufferHns, 0, &wave, nullptr);
  }
  winrt::com_ptr<IAudioCaptureClient> capture;
  if (SUCCEEDED(hr)) hr = client->GetService(IID_PPV_ARGS(capture.put()));
  if (SUCCEEDED(hr)) hr = client->Start();
  if (SUCCEEDED(hr)) *stream = {std::move(client), std::move(capture)};
  return hr;
}

std::string Describe(const char* what, HRESULT hr) {
  char code[16];
  std::snprintf(code, sizeof(code), "0x%08lX", static_cast<unsigned long>(hr));
  return std::string(what) + " (HRESULT " + code + ").";
}

}  // namespace

WasapiLoopbackSource::~WasapiLoopbackSource() { Stop(); }

void WasapiLoopbackSource::Start(PacketHandler on_packet, ErrorHandler on_error) {
  Stop();
  stop_ = false;
  auto opened = std::make_shared<std::promise<HRESULT>>();
  auto open_result = opened->get_future();
  thread_ = std::thread([this, on_packet = std::move(on_packet),
                         on_error = std::move(on_error), opened] {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const AudioFormat audio = format();
    std::optional<LoopbackStream> stream{LoopbackStream{}};
    const HRESULT hr = Open(audio, &*stream);
    opened->set_value(hr);
    if (FAILED(hr)) {
      winrt::uninit_apartment();
      return;
    }

    DWORD last_reopen = 0;
    while (!stop_) {
      HRESULT result = S_OK;
      bool delivered = false;
      if (stream) {
        UINT32 packet_frames = 0;
        while (SUCCEEDED(result = stream->capture->GetNextPacketSize(&packet_frames)) &&
               packet_frames > 0) {
          BYTE* data = nullptr;
          UINT32 frames = 0;
          DWORD flags = 0;
          UINT64 qpc_hns = 0;
          result = stream->capture->GetBuffer(&data, &frames, &flags, nullptr, &qpc_hns);
          if (FAILED(result)) break;
          if (frames > 0) {
            on_packet({reinterpret_cast<const float*>(data), frames,
                       static_cast<int64_t>(qpc_hns), (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0});
            delivered = true;
          }
          stream->capture->ReleaseBuffer(frames);
        }
      }
      if (result == AUDCLNT_E_DEVICE_INVALIDATED) {
        stream.reset();  // Reopened below.
      } else if (FAILED(result)) {
        on_error({ErrorCode::kAudioUnavailable,
                  Describe("System audio capture failed", result), result});
        break;
      }
      if (!stream && GetTickCount() - last_reopen >= kReopenMs) {
        last_reopen = GetTickCount();
        LoopbackStream reopened;
        if (SUCCEEDED(Open(audio, &reopened))) stream = std::move(reopened);
      }
      if (!delivered) on_packet({nullptr, 0, QpcNowHns(), true});
      Sleep(kPollMs);
    }
    if (stream) stream->client->Stop();
    stream.reset();
    winrt::uninit_apartment();
  });

  const HRESULT hr = open_result.get();
  if (FAILED(hr)) {
    thread_.join();
    throw RecorderErrorException(
        ErrorCode::kAudioUnavailable,
        hr == E_NOTFOUND ? "There is no audio output device to record."
                         : Describe("Cannot record the system audio", hr),
        hr);
  }
}

void WasapiLoopbackSource::Stop() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
}

}  // namespace desktop_screen_recorder
