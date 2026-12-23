#include "pulse_audio_source.h"

#include <gst/app/gstappsink.h>

#include <atomic>
#include <optional>
#include <utility>

#include "arrival_clock.h"
#include "gst_pipeline.h"
#include "media_clock.h"

namespace desktop_screen_recorder {

namespace {

using namespace std::chrono_literals;

constexpr const char* kPluginsBase = "gstreamer1.0-plugins-base";
constexpr const char* kPluginsGood = "gstreamer1.0-plugins-good";

constexpr gint64 kLatencyUs = 10'000;  // Size of a packet.
constexpr gint64 kBufferUs = 200'000;
constexpr auto kPacketTimeout = 50ms;
constexpr auto kStartTimeout = 1s;
constexpr auto kReopenInterval = 500ms;
// Packets can arrive in bursts, in virtual machines about 200 ms late. A
// heartbeat says that nothing older is on its way.
constexpr int64_t kHeartbeatDelayHns = 3'000'000;

}  // namespace

// An open stream of the server.
class PulseAudioSource::Stream {
 public:
  // With |only_this_device| the stream fails instead of recording another one.
  Stream(const std::string& device, bool only_this_device, const AudioFormat& format)
      : format_(format), device_(device), device_changed_(only_this_device) {
    source_ = MakeGstElement("pulsesrc", kPluginsGood, ErrorCode::kAudioUnavailable);
    // Its timestamps are wrong by up to 200 ms, and "skew", the default, loses
    // audio. Without slaving they only count the samples; ArrivalClock tells
    // the time.
    gst_util_set_object_arg(G_OBJECT(source_.get()), "slave-method", "none");
    g_object_set(source_.get(), "device", device.c_str(), "provide-clock", FALSE, "latency-time",
                 kLatencyUs, "buffer-time", kBufferUs, nullptr);
    if (only_this_device) {
      // Emitted by a thread of the PulseAudio client, which must not be asked
      // for the device here.
      g_signal_connect(source_.get(), "notify::current-device",
                       G_CALLBACK(+[](GstElement*, GParamSpec*, std::atomic<bool>* changed) {
                         *changed = true;
                       }),
                       &device_changed_);
    }
    sink_ = MakeGstElement("appsink", kPluginsBase, ErrorCode::kAudioUnavailable);
    const GstCapsPtr caps(gst_caps_new_simple(
        "audio/x-raw", "format", G_TYPE_STRING, "F32LE", "layout", G_TYPE_STRING, "interleaved",
        "rate", G_TYPE_INT, static_cast<int>(format.sample_rate), "channels", G_TYPE_INT,
        static_cast<int>(format.channels), nullptr));
    g_object_set(sink_.get(), "caps", caps.get(), "sync", FALSE, nullptr);
    pipeline_ = std::make_unique<GstPipeline>(
        std::initializer_list<GstElement*>{source_.get(), sink_.get()}, nullptr);
    pipeline_->Play();
  }

  // Passes a packet on, if one arrives in time.
  bool Deliver(std::chrono::nanoseconds timeout, const PacketHandler& on_packet) {
    const GstSamplePtr sample(gst_app_sink_try_pull_sample(
        GST_APP_SINK(sink_.get()), static_cast<GstClockTime>(timeout.count())));
    if (!sample || !IsRightDevice()) return false;
    const int64_t arrival = MonotonicNowHns();
    GstBuffer* buffer = gst_sample_get_buffer(sample.get());
    GstMapInfo map;
    if (!gst_buffer_map(buffer, &map, GST_MAP_READ)) return false;
    const auto frames = static_cast<uint32_t>(map.size / (sizeof(float) * format_.channels));
    const auto start = static_cast<int64_t>(GST_BUFFER_PTS(buffer) / 100);
    const int64_t end = start + int64_t{frames} * 10'000'000 / format_.sample_rate;
    on_packet({reinterpret_cast<const float*>(map.data), frames,
               clock_.Update(end, arrival) + start, false});
    gst_buffer_unmap(buffer, &map);
    return true;
  }

  // Waits until audio arrives or the stream fails. A device that sends nothing
  // yet is fine.
  void WaitForStart() {
    const auto deadline = std::chrono::steady_clock::now() + kStartTimeout;
    while (!error() && std::chrono::steady_clock::now() < deadline) {
      if (Deliver(kPacketTimeout, [](const AudioPacket&) {})) return;
    }
  }

  std::optional<RecorderError> error() const {
    return wrong_device_ ? wrong_device_ : pipeline_->error();
  }

 private:
  // The server moves a stream to another device when its own is unplugged, and
  // PipeWire also opens another one when it does not know the name.
  bool IsRightDevice() {
    if (!device_changed_.exchange(false)) return !wrong_device_;
    gchar* name = nullptr;
    g_object_get(source_.get(), "current-device", &name, nullptr);
    const std::string current = name ? name : "";
    g_free(name);
    if (current == device_) return true;
    wrong_device_ = RecorderError{ErrorCode::kAudioDeviceNotFound,
                                  "The device is not connected.", std::nullopt};
    return false;
  }

  const AudioFormat format_;
  const std::string device_;
  std::atomic<bool> device_changed_;
  std::optional<RecorderError> wrong_device_;
  GstElementPtr source_;
  GstElementPtr sink_;
  std::unique_ptr<GstPipeline> pipeline_;
  ArrivalClock clock_;
};

PulseAudioSource::PulseAudioSource(std::string device, WhenUnplugged when_unplugged)
    : device_(std::move(device)), when_unplugged_(when_unplugged) {}

PulseAudioSource::~PulseAudioSource() { Stop(); }

std::unique_ptr<PulseAudioSource::Stream> PulseAudioSource::OpenStream() const {
  return std::make_unique<Stream>(device_, when_unplugged_ == WhenUnplugged::kSilence, format());
}

void PulseAudioSource::Start(PacketHandler on_packet, ErrorHandler) {
  EnsureGStreamerStarted();
  std::unique_ptr<Stream> stream;
  std::optional<RecorderError> error;
  try {
    stream = OpenStream();
    stream->WaitForStart();
    error = stream->error();
  } catch (const RecorderErrorException& e) {
    error = e.error();
  }
  if (error) {
    throw RecorderErrorException(
        ErrorCode::kAudioUnavailable,
        (device_ == kSystemOutput ? "Cannot record the system audio: "
                                  : "Cannot record the microphone: ") +
            error->message,
        error->hresult);
  }
  stop_requested_ = false;
  thread_ = std::thread([this, stream = std::move(stream),
                         on_packet = std::move(on_packet)]() mutable {
    Run(std::move(stream), on_packet);
  });
}

void PulseAudioSource::Stop() {
  {
    std::lock_guard lock(mutex_);
    stop_requested_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool PulseAudioSource::Sleep(std::chrono::milliseconds time) {
  std::unique_lock lock(mutex_);
  return !wake_.wait_for(lock, time, [this] { return stop_requested_; });
}

void PulseAudioSource::Run(std::unique_ptr<Stream> stream, const PacketHandler& on_packet) {
  while (Sleep(0ms)) {
    if (stream && stream->Deliver(kPacketTimeout, on_packet)) continue;
    on_packet({nullptr, 0, MonotonicNowHns() - kHeartbeatDelayHns, true});
    if (stream && !stream->error()) continue;
    // The device or the server went away.
    stream.reset();
    if (!Sleep(kReopenInterval)) return;
    try {
      stream = OpenStream();
    } catch (const RecorderErrorException&) {  // Not back yet.
    }
  }
}

}  // namespace desktop_screen_recorder
