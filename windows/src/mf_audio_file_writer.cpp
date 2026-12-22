#include "mf_audio_file_writer.h"

#include <mfapi.h>

#include <utility>

#include "mf_common.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

MfAudioFileWriter::MfAudioFileWriter(std::wstring path) : path_(std::move(path)) {
  EnsureMediaFoundationStarted();
}

MfAudioFileWriter::~MfAudioFileWriter() { writer_ = nullptr; }

void MfAudioFileWriter::Open(const AudioStreamConfig& config) {
  config_ = config;
  writer_ = nullptr;

  winrt::com_ptr<IMFAttributes> attributes;
  HRESULT hr = MFCreateAttributes(attributes.put(), 1);
  if (SUCCEEDED(hr)) {
    hr = attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
  }
  winrt::com_ptr<IMFSinkWriter> writer;
  if (SUCCEEDED(hr)) {
    hr = MFCreateSinkWriterFromURL(path_.c_str(), nullptr, attributes.get(), writer.put());
  }
  if (SUCCEEDED(hr)) hr = AddAacStream(writer.get(), config_, &stream_index_);
  if (SUCCEEDED(hr)) hr = writer->BeginWriting();
  if (FAILED(hr)) {
    writer = nullptr;
    DeleteFileW(path_.c_str());  // Remove a half-created file.
    throw RecorderErrorException(FileOpenErrorCode(hr, ErrorCode::kEncoderUnavailable),
                                 DescribeHresult("Failed to create the M4A writer", hr), hr);
  }
  writer_ = std::move(writer);
}

void MfAudioFileWriter::WriteAudio(const float* samples, uint32_t frames,
                                   int64_t timestamp_hns) {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The audio file is not open.");
  }
  const winrt::com_ptr<IMFSample> sample =
      CreatePcm16Sample(samples, frames, timestamp_hns, config_);
  CheckHresult(writer_->WriteSample(stream_index_, sample.get()), ErrorCode::kRecordingFailed,
               "Failed to encode the audio file");
}

void MfAudioFileWriter::Finalize() {
  if (!writer_) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed, "The audio file is not open.");
  }
  const HRESULT hr = writer_->Finalize();
  writer_ = nullptr;
  CheckHresult(hr, ErrorCode::kFinalizationFailed, "Failed to finalize the M4A file");
}

}  // namespace desktop_screen_recorder
