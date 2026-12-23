#include "test/audio_test_utils.h"

#include <gst/app/gstappsink.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "src/gst_pipeline.h"

namespace desktop_screen_recorder {
namespace test {

double DecodedAudio::seconds() const {
  return static_cast<double>(samples.size()) / channels / sample_rate;
}

float DecodedAudio::At(double time) const {
  return samples.at(static_cast<size_t>(time * sample_rate) * channels);
}

double DecodedAudio::FindTone(double frequency) const {
  // The level of the tone in each 5 ms (Goertzel algorithm). It begins where
  // the level reaches half of its maximum.
  const size_t window = sample_rate / 200;
  const double coefficient = 2 * std::cos(2 * std::numbers::pi * frequency / sample_rate);
  std::vector<double> levels;
  for (size_t start = 0; (start + window) * channels <= samples.size(); start += window) {
    double s1 = 0;
    double s2 = 0;
    for (size_t i = 0; i < window; ++i) {
      const double s0 = samples[(start + i) * channels] + coefficient * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    const double power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
    levels.push_back(2 * std::sqrt(std::max(power, 0.0)) / static_cast<double>(window));
  }
  const double peak = levels.empty() ? 0 : *std::max_element(levels.begin(), levels.end());
  if (peak < 0.02) return -1;
  const auto begin =
      std::find_if(levels.begin(), levels.end(), [&](double level) { return level >= peak / 2; });
  return static_cast<double>(begin - levels.begin()) / 200;
}

DecodedAudio DecodeAudio(const std::string& path) {
  EnsureGStreamerStarted();
  const bool wav = path.ends_with(".wav");
  // The elements between the file and its audio. An audio-only pipeline does
  // not link the video of an MP4 file.
  const std::string description =
      std::string("filesrc name=file ! ") +
      (wav ? "wavparse name=parser" : "qtdemux ! aacparse name=parser ! faad") +
      " ! audioconvert ! audio/x-raw,format=F32LE ! appsink name=sink sync=false";
  GError* error = nullptr;
  const GstElementPtr pipeline(
      GST_ELEMENT(gst_object_ref_sink(gst_parse_launch(description.c_str(), &error))));
  if (error) throw std::runtime_error(error->message);
  const GstElementPtr file(gst_bin_get_by_name(GST_BIN(pipeline.get()), "file"));
  const GstElementPtr sink(gst_bin_get_by_name(GST_BIN(pipeline.get()), "sink"));
  g_object_set(file.get(), "location", path.c_str(), nullptr);
  gst_element_set_state(pipeline.get(), GST_STATE_PLAYING);

  DecodedAudio audio;
  audio.codec = wav ? "audio/x-wav" : "audio/mpeg";
  while (const GstSamplePtr sample{
      gst_app_sink_try_pull_sample(GST_APP_SINK(sink.get()), 5 * GST_SECOND)}) {
    if (audio.channels == 0) {
      const GstStructure* format = gst_caps_get_structure(gst_sample_get_caps(sample.get()), 0);
      int rate = 0;
      int channels = 0;
      gst_structure_get(format, "rate", G_TYPE_INT, &rate, "channels", G_TYPE_INT, &channels,
                        nullptr);
      audio.sample_rate = static_cast<uint32_t>(rate);
      audio.channels = static_cast<uint32_t>(channels);
      // Unlike other decoders, faad leaves out the first AAC frame.
      if (!wav) audio.samples.resize(size_t{1024} * audio.channels);
    }
    GstMapInfo map;
    GstBuffer* buffer = gst_sample_get_buffer(sample.get());
    gst_buffer_map(buffer, &map, GST_MAP_READ);
    const auto* values = reinterpret_cast<const float*>(map.data);
    audio.samples.insert(audio.samples.end(), values, values + map.size / sizeof(float));
    gst_buffer_unmap(buffer, &map);
  }
  const bool complete = gst_app_sink_is_eos(GST_APP_SINK(sink.get()));
  gst_element_set_state(pipeline.get(), GST_STATE_NULL);
  if (!complete || audio.samples.empty()) throw std::runtime_error("no audio in " + path);
  return audio;
}

std::vector<float> Tone(double frequency, double seconds, float volume) {
  std::vector<float> samples;
  const auto frames = static_cast<size_t>(seconds * 48000);
  for (size_t i = 0; i < frames; ++i) {
    const auto value = static_cast<float>(
        volume * std::sin(2 * std::numbers::pi * frequency * static_cast<double>(i) / 48000));
    samples.insert(samples.end(), {value, value});
  }
  return samples;
}

}  // namespace test
}  // namespace desktop_screen_recorder
