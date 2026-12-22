#include "mf_common.h"

namespace desktop_screen_recorder {

void EnsureMediaFoundationStarted() {
  static const HRESULT result = MFStartup(MF_VERSION, MFSTARTUP_LITE);
  CheckHresult(result, ErrorCode::kEncoderUnavailable, "Failed to start Media Foundation");
}

HRESULT AddAacStream(IMFSinkWriter* writer, const AudioStreamConfig& config,
                     DWORD* stream_index) {
  winrt::com_ptr<IMFMediaType> output;
  HRESULT hr = MFCreateMediaType(output.put());
  if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, config.sample_rate);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, config.channels);
  if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, config.bitrate / 8);
  if (SUCCEEDED(hr)) hr = writer->AddStream(output.get(), stream_index);

  // The AAC encoder takes 16-bit PCM; CreatePcm16Sample() converts.
  winrt::com_ptr<IMFMediaType> input;
  if (SUCCEEDED(hr)) hr = MFCreateMediaType(input.put());
  if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, config.sample_rate);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, config.channels);
  if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, config.channels * 2);
  if (SUCCEEDED(hr)) {
    hr = input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,
                          config.sample_rate * config.channels * 2);
  }
  if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(*stream_index, input.get(), nullptr);
  return hr;
}

winrt::com_ptr<IMFSample> CreatePcm16Sample(const float* samples, uint32_t frames,
                                            int64_t timestamp_hns,
                                            const AudioStreamConfig& config) {
  const uint32_t values = frames * config.channels;
  const DWORD size = values * sizeof(int16_t);
  winrt::com_ptr<IMFMediaBuffer> buffer;
  CheckHresult(MFCreateMemoryBuffer(size, buffer.put()), ErrorCode::kRecordingFailed,
               "Failed to allocate an audio buffer");
  BYTE* destination = nullptr;
  CheckHresult(buffer->Lock(&destination, nullptr, nullptr), ErrorCode::kRecordingFailed,
               "Failed to lock an audio buffer");
  ConvertToPcm16(samples, values, reinterpret_cast<int16_t*>(destination));
  buffer->Unlock();
  CheckHresult(buffer->SetCurrentLength(size), ErrorCode::kRecordingFailed,
               "Failed to set the audio buffer length");

  winrt::com_ptr<IMFSample> sample;
  CheckHresult(MFCreateSample(sample.put()), ErrorCode::kRecordingFailed,
               "Failed to create a sample");
  CheckHresult(sample->AddBuffer(buffer.get()), ErrorCode::kRecordingFailed,
               "Failed to add a buffer to the sample");
  CheckHresult(sample->SetSampleTime(timestamp_hns), ErrorCode::kRecordingFailed,
               "Failed to set the sample time");
  CheckHresult(sample->SetSampleDuration(int64_t{frames} * 10'000'000 / config.sample_rate),
               ErrorCode::kRecordingFailed, "Failed to set the sample duration");
  return sample;
}

}  // namespace desktop_screen_recorder
