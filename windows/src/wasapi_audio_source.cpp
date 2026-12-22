#include "wasapi_audio_source.h"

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

// An active capture stream.
struct Stream {
  winrt::com_ptr<IAudioClient> client;
  winrt::com_ptr<IAudioCaptureClient> capture;
};

// Opens the endpoint. Returns the failure as an HRESULT; E_NOTFOUND when the
// device does not exist.
HRESULT Open(bool loopback, const std::wstring& device_id, const AudioFormat& format,
             Stream* stream) {
  winrt::com_ptr<IMMDeviceEnumerator> enumerator;
  HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(enumerator.put()));
  winrt::com_ptr<IMMDevice> device;
  if (SUCCEEDED(hr)) {
    if (loopback) {
      hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.put());
    } else if (device_id.empty()) {
      hr = enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, device.put());
    } else {
      // Any failure to find a given id (malformed or unknown) is "not found".
      if (FAILED(enumerator->GetDevice(device_id.c_str(), device.put()))) hr = E_NOTFOUND;
      DWORD state = 0;
      if (SUCCEEDED(hr)) hr = device->GetState(&state);
      if (SUCCEEDED(hr) && state != DEVICE_STATE_ACTIVE) hr = E_NOTFOUND;
    }
  }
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
                            (loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0) |
                                AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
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

std::unique_ptr<WasapiAudioSource> WasapiAudioSource::SystemOutput() {
  return std::unique_ptr<WasapiAudioSource>(new WasapiAudioSource(true, L""));
}

std::unique_ptr<WasapiAudioSource> WasapiAudioSource::Microphone(std::wstring device_id) {
  return std::unique_ptr<WasapiAudioSource>(new WasapiAudioSource(false, std::move(device_id)));
}

WasapiAudioSource::~WasapiAudioSource() { Stop(); }

void WasapiAudioSource::Start(PacketHandler on_packet, ErrorHandler on_error) {
  Stop();
  stop_ = false;
  auto opened = std::make_shared<std::promise<HRESULT>>();
  auto open_result = opened->get_future();
  thread_ = std::thread([this, on_packet = std::move(on_packet),
                         on_error = std::move(on_error), opened] {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const AudioFormat audio = format();
    std::optional<Stream> stream{Stream{}};
    const HRESULT hr = Open(loopback_, device_id_, audio, &*stream);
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
                  Describe(loopback_ ? "System audio capture failed" : "Microphone capture failed",
                           result),
                  result});
        break;
      }
      if (!stream && GetTickCount() - last_reopen >= kReopenMs) {
        last_reopen = GetTickCount();
        Stream reopened;
        if (SUCCEEDED(Open(loopback_, device_id_, audio, &reopened))) stream = std::move(reopened);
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
    if (loopback_) {
      throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                   hr == E_NOTFOUND ? "There is no audio output device to record."
                                                    : Describe("Cannot record the system audio", hr),
                                   hr);
    }
    if (hr == E_NOTFOUND) {
      throw RecorderErrorException(ErrorCode::kAudioDeviceNotFound,
                                   device_id_.empty() ? "There is no microphone to record."
                                                      : "The microphone was not found.",
                                   hr);
    }
    throw RecorderErrorException(ErrorCode::kAudioUnavailable,
                                 Describe("Cannot record the microphone", hr), hr);
  }
}

void WasapiAudioSource::Stop() {
  stop_ = true;
  if (thread_.joinable()) thread_.join();
}

}  // namespace desktop_screen_recorder
