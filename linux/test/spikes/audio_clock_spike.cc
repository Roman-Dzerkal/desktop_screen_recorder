// Experiment: are pulsesrc timestamps usable on the CLOCK_MONOTONIC timeline
// that std::chrono::steady_clock uses, and what does an idle monitor deliver?
//
//   audio_clock_spike "<source element with properties>" [seconds]
#include <gst/app/gstappsink.h>
#include <gst/gst.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
  gst_init(&argc, &argv);
  const char* source = argc > 1 ? argv[1] : "pulsesrc device=@DEFAULT_MONITOR@";
  const double seconds = argc > 2 ? atof(argv[2]) : 8;
  gchar* description = g_strdup_printf(
      "%s ! audioconvert ! audioresample ! "
      "audio/x-raw,format=F32LE,rate=48000,channels=2 ! appsink name=sink sync=false",
      source);
  GstElement* pipeline = gst_parse_launch(description, nullptr);
  g_free(description);
  if (!pipeline) return 2;
  GstClock* clock = gst_system_clock_obtain();  // CLOCK_MONOTONIC by default.
  gst_pipeline_use_clock(GST_PIPELINE(pipeline), clock);
  GstElement* sink = gst_bin_get_by_name(GST_BIN(pipeline), "sink");
  gst_element_set_state(pipeline, GST_STATE_PLAYING);

  using Steady = std::chrono::steady_clock;
  const auto now_ms = [] {
    return std::chrono::duration<double, std::milli>(Steady::now().time_since_epoch()).count();
  };
  printf("%s: GstClock minus steady_clock: %.3f ms\n", source,
         gst_clock_get_time(clock) / 1e6 - now_ms());
  const double begin = now_ms();
  std::vector<double> ages;
  double first = 0, expected = 0, worst_jump = 0;
  long frames = 0;
  while (now_ms() - begin < seconds * 1000) {
    GstSample* sample = gst_app_sink_try_pull_sample(GST_APP_SINK(sink), 500 * GST_MSECOND);
    if (!sample) {
      printf("no audio for 500 ms\n");
      continue;
    }
    GstBuffer* buffer = gst_sample_get_buffer(sample);
    const double time =
        (gst_element_get_base_time(pipeline) + GST_BUFFER_PTS(buffer)) / 1e6;
    const long count = gst_buffer_get_size(buffer) / 8;
    if (frames == 0) first = time;
    else worst_jump = std::max(worst_jump, std::abs(time - expected));
    frames += count;
    expected = time + count / 48.0;
    ages.push_back(now_ms() - expected);
    gst_sample_unref(sample);
  }
  gst_element_set_state(pipeline, GST_STATE_NULL);
  if (ages.empty()) return 1;
  printf("%zu packets, first after %.0f ms, largest jump %.2f ms\n", ages.size(), first - begin,
         worst_jump);
  printf("samples vs timestamps: %+.2f ms\n", frames / 48.0 - (expected - first));
  std::sort(ages.begin(), ages.end());
  printf("age of a packet's end on arrival: min %.1f, median %.1f, max %.1f ms\n", ages.front(),
         ages[ages.size() / 2], ages.back());
  gst_object_unref(sink);
  gst_object_unref(clock);
  gst_object_unref(pipeline);
}
