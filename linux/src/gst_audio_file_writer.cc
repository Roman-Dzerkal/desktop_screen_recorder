#include "gst_audio_file_writer.h"

#include <utility>

#include "output_file.h"

namespace desktop_screen_recorder {

namespace {

// The sizes in a WAV header have 32 bits; leaves room for the header.
constexpr uint64_t kMaxWavBytes = 0xFFFFFFFFull - 1024;

}  // namespace

GstAudioFileWriter::GstAudioFileWriter(std::string path, Format format)
    : path_(std::move(path)), format_(format) {}

GstAudioFileWriter::~GstAudioFileWriter() = default;

void GstAudioFileWriter::Open(const AudioStreamConfig& config) {
  EnsureGStreamerStarted();
  const bool wav = format_ == Format::kWav;
  frame_bytes_ = config.channels * sizeof(int16_t);
  bytes_ = 0;
  track_.emplace(wav ? AudioTrack::Pcm(config) : AudioTrack::Aac(config));
  GstElementPtr container = MakeGstElement(wav ? "wavenc" : "mp4mux", "gstreamer1.0-plugins-good",
                                           ErrorCode::kEncoderUnavailable);
  GstElementPtr sink = MakeFileSink(path_);
  CreateOutputFile(path_);
  pipeline_ = std::make_unique<GstPipeline>(
      std::initializer_list<GstElement*>{container.get(), sink.get()}, nullptr);
  track_->AddTo(*pipeline_, container.get());
  pipeline_->Play();
}

void GstAudioFileWriter::WriteAudio(const float* samples, uint32_t frames, int64_t) {
  bytes_ += uint64_t{frames} * frame_bytes_;
  if (format_ == Format::kWav && bytes_ > kMaxWavBytes) {
    throw RecorderErrorException(ErrorCode::kRecordingFailed,
                                 "The WAV file reached its 4 GB limit.");
  }
  track_->Write(*pipeline_, samples, frames);
}

void GstAudioFileWriter::Finalize() {
  track_->End();
  pipeline_->Finish("audio");
}

std::unique_ptr<IAudioFileWriter> CreateAudioFileWriter(const std::string& path) {
  const auto has_extension = [&path](const char* extension) {
    const size_t dot = path.rfind('.');
    return dot != std::string::npos && g_ascii_strcasecmp(path.c_str() + dot, extension) == 0;
  };
  using Format = GstAudioFileWriter::Format;
  if (has_extension(".m4a")) return std::make_unique<GstAudioFileWriter>(path, Format::kM4a);
  if (has_extension(".wav")) return std::make_unique<GstAudioFileWriter>(path, Format::kWav);
  throw RecorderErrorException(ErrorCode::kInvalidOutputPath,
                               "The separate audio file must be an .m4a or .wav file.");
}

}  // namespace desktop_screen_recorder
