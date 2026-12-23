#include "audio_track.h"

#include <gst/app/gstappsrc.h>

#include <algorithm>

#include "pcm16.h"

namespace desktop_screen_recorder {

namespace {

constexpr const char* kPluginsBase = "gstreamer1.0-plugins-base";
constexpr const char* kPluginsGood = "gstreamer1.0-plugins-good";
constexpr const char* kPluginsBad = "gstreamer1.0-plugins-bad";

// The decoded audio of voaacenc comes this much later than what was encoded.
// Leaving out as much at the start puts the rest in its place.
constexpr uint32_t kAacDelayFrames = 1600;
// Pushes the end of the audio out of the encoder: the delay, and a last AAC
// frame of 1024 that may be incomplete.
constexpr uint32_t kAacPaddingFrames = 3 * 1024;

}  // namespace

AudioTrack::AudioTrack(const AudioStreamConfig& config, uint32_t encoder_delay, uint32_t padding)
    : config_(config), skip_(encoder_delay), padding_(padding) {
  elements_.push_back(MakeGstElement("appsrc", kPluginsBase, ErrorCode::kEncoderUnavailable));
  const GstCapsPtr caps(gst_caps_new_simple(
      "audio/x-raw", "format", G_TYPE_STRING, "S16LE", "layout", G_TYPE_STRING, "interleaved",
      "rate", G_TYPE_INT, static_cast<int>(config.sample_rate), "channels", G_TYPE_INT,
      static_cast<int>(config.channels), nullptr));
  if (config.channels == 2) {
    gst_caps_set_simple(caps.get(), "channel-mask", GST_TYPE_BITMASK, guint64{3}, nullptr);
  }
  g_object_set(elements_.front().get(), "caps", caps.get(), "format", GST_FORMAT_TIME, "max-bytes",
               guint64{0}, nullptr);
}

AudioTrack AudioTrack::Aac(const AudioStreamConfig& config) {
  AudioTrack track(config, kAacDelayFrames, kAacPaddingFrames);
  GstElementPtr encoder =
      MakeGstElement("voaacenc", kPluginsBad, ErrorCode::kEncoderUnavailable);
  g_object_set(encoder.get(), "bitrate", static_cast<int>(config.bitrate), nullptr);
  track.elements_.push_back(std::move(encoder));
  track.elements_.push_back(
      MakeGstElement("aacparse", kPluginsGood, ErrorCode::kEncoderUnavailable));
  return track;
}

AudioTrack AudioTrack::Pcm(const AudioStreamConfig& config) { return AudioTrack(config, 0, 0); }

void AudioTrack::AddTo(GstPipeline& pipeline, GstElement* target) const {
  std::vector<GstElement*> elements;
  for (const GstElementPtr& element : elements_) elements.push_back(element.get());
  pipeline.AddBranch(elements, target);
}

GstFlowReturn AudioTrack::Push(const int16_t* samples, uint32_t frames) {
  const size_t bytes = size_t{frames} * config_.channels * sizeof(int16_t);
  GstBuffer* buffer = gst_buffer_new_memdup(samples, bytes);
  const auto time = [this](int64_t frame) {
    return gst_util_uint64_scale(static_cast<guint64>(frame), GST_SECOND, config_.sample_rate);
  };
  GST_BUFFER_PTS(buffer) = time(position_);
  position_ += frames;
  GST_BUFFER_DURATION(buffer) = time(position_) - GST_BUFFER_PTS(buffer);
  return gst_app_src_push_buffer(GST_APP_SRC(elements_.front().get()), buffer);
}

void AudioTrack::Write(const GstPipeline& pipeline, const float* samples, uint32_t frames) {
  const uint32_t skipped = std::min(skip_, frames);
  skip_ -= skipped;
  frames -= skipped;
  if (frames == 0) return;
  const uint32_t values = frames * config_.channels;
  buffer_.resize(values);
  ConvertToPcm16(samples + size_t{skipped} * config_.channels, values, buffer_.data());
  pipeline.CheckFlow(Push(buffer_.data(), frames), "audio");
}

void AudioTrack::End() {
  if (padding_ > 0) {
    // A track shorter than the delay still gets its frames.
    buffer_.assign(size_t{padding_} * config_.channels, 0);
    Push(buffer_.data(), padding_);
  }
  gst_app_src_end_of_stream(GST_APP_SRC(elements_.front().get()));
}

}  // namespace desktop_screen_recorder
