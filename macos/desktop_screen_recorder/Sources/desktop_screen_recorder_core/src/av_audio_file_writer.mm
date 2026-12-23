#include "av_audio_file_writer.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include "output_file.h"

namespace desktop_screen_recorder {

namespace {

std::string Describe(NSError* error) {
  return error.localizedDescription.UTF8String ?: "unknown error";
}

std::string LowerExtension(const std::string& path) {
  const auto dot = path.find_last_of('.');
  const auto slash = path.find_last_of('/');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
  std::string extension = path.substr(dot);
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return extension;
}

}  // namespace

AvAudioFileWriter::AvAudioFileWriter(std::string path, AudioTrackFormat format)
    : path_(std::move(path)), format_(format) {}

AvAudioFileWriter::~AvAudioFileWriter() {
  if (writer_ && writer_.status == AVAssetWriterStatusWriting) [writer_ cancelWriting];
}

void AvAudioFileWriter::Open(const AudioStreamConfig& config) {
  @autoreleasepool {
    CreateOutputFile(path_);  // Maps errno to the error codes.
    NSURL* url = [NSURL fileURLWithPath:@(path_.c_str())];
    [[NSFileManager defaultManager] removeItemAtURL:url error:nil];  // AVAssetWriter wants none.
    NSError* error = nil;
    AVFileType type = format_ == AudioTrackFormat::kAac ? AVFileTypeAppleM4A : AVFileTypeWAVE;
    AVAssetWriter* writer = [[AVAssetWriter alloc] initWithURL:url fileType:type error:&error];
    auto track = std::make_unique<AudioTrackInput>(config, format_);
    if (!writer || ![writer canAddInput:track->input()]) {
      throw RecorderErrorException(ErrorCode::kEncoderUnavailable,
                                   "Failed to create the audio file \"" + path_ +
                                       "\": " + Describe(error) + ".",
                                   static_cast<PlatformErrorCode>(error.code));
    }
    [writer addInput:track->input()];
    if (![writer startWriting]) {
      NSError* failure = writer.error;
      throw RecorderErrorException(ErrorCode::kFileAccessDenied,
                                   "Failed to write the audio file \"" + path_ +
                                       "\": " + Describe(failure) + ".",
                                   static_cast<PlatformErrorCode>(failure.code));
    }
    [writer startSessionAtSourceTime:kCMTimeZero];
    track->WriterStarted();
    writer_ = writer;
    track_ = std::move(track);
  }
}

void AvAudioFileWriter::WriteAudio(const float* samples, uint32_t frames, int64_t timestamp_hns) {
  @autoreleasepool {
    track_->WriteAudio(samples, frames, timestamp_hns);
  }
}

void AvAudioFileWriter::Finalize() {
  @autoreleasepool {
    if (!writer_ || writer_.status != AVAssetWriterStatusWriting) {
      throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                   "The audio file \"" + path_ + "\" is not open.");
    }
    try {
      track_->Finish();
    } catch (const RecorderErrorException&) {
      [writer_ cancelWriting];
      throw;
    }
    dispatch_semaphore_t finished = dispatch_semaphore_create(0);
    [writer_ finishWritingWithCompletionHandler:^{
      dispatch_semaphore_signal(finished);
    }];
    dispatch_semaphore_wait(finished, DISPATCH_TIME_FOREVER);
    if (writer_.status != AVAssetWriterStatusCompleted) {
      NSError* error = writer_.error;
      throw RecorderErrorException(ErrorCode::kFinalizationFailed,
                                   "Failed to finalize the audio file: " + Describe(error) + ".",
                                   static_cast<PlatformErrorCode>(error.code));
    }
  }
}

std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::string& path) {
  const std::string extension = LowerExtension(path);
  if (extension == ".m4a") return std::make_unique<AvAudioFileWriter>(path, AudioTrackFormat::kAac);
  if (extension == ".wav") {
    return std::make_unique<AvAudioFileWriter>(path, AudioTrackFormat::kPcm16);
  }
  throw RecorderErrorException(ErrorCode::kInvalidOutputPath,
                               "The separate audio file must end in .m4a or .wav: \"" + path +
                                   "\".");
}

}  // namespace desktop_screen_recorder
