#include "wav_file_writer.h"

#include <cstring>
#include <utility>

#include "hresult_errors.h"
#include "pcm16.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

constexpr uint32_t kHeaderBytes = 44;
// The RIFF size field (file size - 8) must fit in 32 bits.
constexpr uint64_t kMaxDataBytes = 0xFFFFFFFFull - (kHeaderBytes - 8);

void PutU16(uint8_t* at, uint16_t value) { std::memcpy(at, &value, sizeof(value)); }
void PutU32(uint8_t* at, uint32_t value) { std::memcpy(at, &value, sizeof(value)); }

// A canonical 16-bit PCM WAV header for |data_bytes| of samples.
void FillHeader(uint8_t* header, const AudioStreamConfig& config, uint32_t data_bytes) {
  const uint16_t block_align = static_cast<uint16_t>(config.channels * 2);
  std::memcpy(header, "RIFF", 4);
  PutU32(header + 4, kHeaderBytes - 8 + data_bytes);
  std::memcpy(header + 8, "WAVEfmt ", 8);
  PutU32(header + 16, 16);  // Size of the fmt chunk.
  PutU16(header + 20, 1);   // WAVE_FORMAT_PCM.
  PutU16(header + 22, static_cast<uint16_t>(config.channels));
  PutU32(header + 24, config.sample_rate);
  PutU32(header + 28, config.sample_rate * block_align);
  PutU16(header + 32, block_align);
  PutU16(header + 34, 16);  // Bits per sample.
  std::memcpy(header + 36, "data", 4);
  PutU32(header + 40, data_bytes);
}

bool WriteAll(HANDLE file, const void* data, DWORD size) {
  DWORD written = 0;
  return WriteFile(file, data, size, &written, nullptr) && written == size;
}

}  // namespace

WavFileWriter::WavFileWriter(std::wstring path) : path_(std::move(path)) {}

WavFileWriter::~WavFileWriter() { Close(); }

void WavFileWriter::Close() {
  if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_);
  file_ = INVALID_HANDLE_VALUE;
}

void WavFileWriter::Open(const AudioStreamConfig& config) {
  Close();
  config_ = config;
  data_bytes_ = 0;
  file_ = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file_ == INVALID_HANDLE_VALUE) {
    const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    throw RecorderErrorException(FileOpenErrorCode(hr, ErrorCode::kFileAccessDenied),
                                 DescribeHresult("Failed to create the WAV file", hr), hr);
  }
  // The sizes are filled in by Finalize().
  uint8_t header[kHeaderBytes];
  FillHeader(header, config_, 0);
  if (!WriteAll(file_, header, kHeaderBytes)) {
    const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    Close();
    DeleteFileW(path_.c_str());
    throw RecorderErrorException(FileOpenErrorCode(hr, ErrorCode::kFileAccessDenied),
                                 DescribeHresult("Failed to write the WAV header", hr), hr);
  }
}

void WavFileWriter::WriteAudio(const float* samples, uint32_t frames, int64_t) {
  if (file_ == INVALID_HANDLE_VALUE) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed, "The audio file is not open.");
  }
  const uint32_t values = frames * config_.channels;
  const DWORD size = values * sizeof(int16_t);
  if (data_bytes_ + size > kMaxDataBytes) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 "The WAV file reached its 4 GB limit.");
  }
  buffer_.resize(values);
  ConvertToPcm16(samples, values, buffer_.data());
  if (!WriteAll(file_, buffer_.data(), size)) {
    const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 DescribeHresult("Failed to write the WAV file", hr), hr);
  }
  data_bytes_ += size;
}

void WavFileWriter::Finalize() {
  if (file_ == INVALID_HANDLE_VALUE) {
    throw RecorderErrorException(ErrorCode::kFinalizationFailed, "The audio file is not open.");
  }
  uint8_t header[kHeaderBytes];
  FillHeader(header, config_, static_cast<uint32_t>(data_bytes_));
  const bool ok = SetFilePointer(file_, 0, nullptr, FILE_BEGIN) == 0 &&
                  WriteAll(file_, header, kHeaderBytes);
  const HRESULT hr = ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
  Close();
  CheckHresult(hr, ErrorCode::kFinalizationFailed, "Failed to finalize the WAV file");
}

}  // namespace desktop_screen_recorder
