#ifndef DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_

#include <windows.h>
#include <unknwn.h>
#include <audioclient.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmdeviceapi.h>

#include <winrt/base.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace desktop_screen_recorder {
namespace test {

// Plays a sine tone on the default output device. Returns false if there is
// no output device. Blocks for |milliseconds|.
inline bool PlayTone(int milliseconds, float amplitude = 0.3f, float frequency = 1000.0f) {
  winrt::com_ptr<IMMDeviceEnumerator> enumerator;
  winrt::com_ptr<IMMDevice> device;
  winrt::com_ptr<IAudioClient> client;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                              IID_PPV_ARGS(enumerator.put()))) ||
      FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.put())) ||
      FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                              client.put_void()))) {
    return false;
  }
  WAVEFORMATEX wave{WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0};
  const REFERENCE_TIME buffer_hns = (milliseconds + 200) * 10'000LL;
  if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                    AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                buffer_hns, 0, &wave, nullptr))) {
    return false;
  }
  winrt::com_ptr<IAudioRenderClient> render;
  if (FAILED(client->GetService(IID_PPV_ARGS(render.put())))) return false;
  const UINT32 frames = 48 * milliseconds;
  BYTE* data = nullptr;
  if (FAILED(render->GetBuffer(frames, &data))) return false;
  auto* samples = reinterpret_cast<float*>(data);
  for (UINT32 i = 0; i < frames; ++i) {
    const float value =
        amplitude * std::sin(2.0f * 3.14159265f * frequency * static_cast<float>(i) / 48000.0f);
    samples[i * 2] = value;
    samples[i * 2 + 1] = value;
  }
  render->ReleaseBuffer(frames, 0);
  client->Start();
  Sleep(milliseconds + 100);
  client->Stop();
  return true;
}

struct AudioTrack {
  GUID subtype{};  // Of the file, e.g. MFAudioFormat_AAC.
  uint32_t sample_rate = 0;
  uint32_t channels = 0;
  int64_t duration_hns = 0;  // Of the decoded samples.
  int64_t first_sample_hns = -1;
  std::vector<float> samples;  // Decoded, interleaved, from first_sample_hns.
};

// Decodes the first audio stream of a file. Returns false if it has none.
inline bool ReadAudioTrack(const std::wstring& path, AudioTrack* track) {
  if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return false;
  bool ok = false;
  {
    winrt::com_ptr<IMFSourceReader> reader;
    winrt::com_ptr<IMFMediaType> native;
    const auto stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    if (SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, reader.put())) &&
        SUCCEEDED(reader->GetNativeMediaType(stream, 0, native.put()))) {
      native->GetGUID(MF_MT_SUBTYPE, &track->subtype);
      winrt::com_ptr<IMFMediaType> pcm;
      MFCreateMediaType(pcm.put());
      pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
      if (SUCCEEDED(reader->SetCurrentMediaType(stream, nullptr, pcm.get()))) {
        winrt::com_ptr<IMFMediaType> current;
        reader->GetCurrentMediaType(stream, current.put());
        track->sample_rate = MFGetAttributeUINT32(current.get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 0);
        track->channels = MFGetAttributeUINT32(current.get(), MF_MT_AUDIO_NUM_CHANNELS, 0);
        while (true) {
          DWORD flags = 0;
          LONGLONG timestamp = 0;
          winrt::com_ptr<IMFSample> sample;
          if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, &timestamp, sample.put()))) {
            break;
          }
          if (sample) {
            if (track->first_sample_hns < 0) track->first_sample_hns = timestamp;
            winrt::com_ptr<IMFMediaBuffer> buffer;
            sample->ConvertToContiguousBuffer(buffer.put());
            BYTE* data = nullptr;
            DWORD length = 0;
            buffer->Lock(&data, nullptr, &length);
            const auto* values = reinterpret_cast<const float*>(data);
            track->samples.insert(track->samples.end(), values, values + length / sizeof(float));
            buffer->Unlock();
          }
          if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            ok = track->channels > 0;
            break;
          }
        }
        if (ok) {
          track->duration_hns = static_cast<int64_t>(track->samples.size() / track->channels) *
                                10'000'000 / track->sample_rate;
        }
      }
    }
  }
  MFShutdown();
  return ok;
}

struct VideoFrameSample {
  int64_t time_hns;
  uint8_t center_red;  // Red channel of the center pixel.
  uint32_t center_argb;  // The center pixel as 0xAARRGGBB.
};

// Decodes the video of a file to RGB32 and returns the center pixel's red
// value of every frame.
inline std::vector<VideoFrameSample> ReadCenterRed(const std::wstring& path) {
  std::vector<VideoFrameSample> frames;
  if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) return frames;
  {
    winrt::com_ptr<IMFAttributes> attributes;
    MFCreateAttributes(attributes.put(), 1);
    attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    winrt::com_ptr<IMFSourceReader> reader;
    const auto stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    if (SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), attributes.get(), reader.put()))) {
      winrt::com_ptr<IMFMediaType> rgb;
      MFCreateMediaType(rgb.put());
      rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
      rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
      reader->SetCurrentMediaType(stream, nullptr, rgb.get());
      winrt::com_ptr<IMFMediaType> current;
      reader->GetCurrentMediaType(stream, current.put());
      UINT32 width = 0, height = 0;
      MFGetAttributeSize(current.get(), MF_MT_FRAME_SIZE, &width, &height);
      while (width > 0) {
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        winrt::com_ptr<IMFSample> sample;
        if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, &timestamp, sample.put()))) break;
        if (sample) {
          winrt::com_ptr<IMFMediaBuffer> buffer;
          sample->ConvertToContiguousBuffer(buffer.put());
          BYTE* data = nullptr;
          buffer->Lock(&data, nullptr, nullptr);
          const BYTE* pixel = data + (size_t{height / 2} * width + width / 2) * 4;
          frames.push_back({timestamp, pixel[2],
                            0xFF000000u | uint32_t{pixel[2]} << 16 | uint32_t{pixel[1]} << 8 |
                                pixel[0]});
          buffer->Unlock();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
      }
    }
  }
  MFShutdown();
  return frames;
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_AUDIO_TEST_UTILS_H_
