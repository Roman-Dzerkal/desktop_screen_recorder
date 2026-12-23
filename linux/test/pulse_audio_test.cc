// Records from the virtual sound card that run_tests.sh starts.

#include <gtest/gtest.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "src/gst_pipeline.h"
#include "src/media_clock.h"
#include "src/pulse_audio_device_provider.h"
#include "src/pulse_audio_source.h"
#include "src/pulse_audio_sources.h"
#include "src/randr_monitor_provider.h"
#include "src/x11_session_factory.h"
#include "test/audio_test_utils.h"
#include "test/temp_dir.h"
#include "test/x11_test_screen.h"
#include "test/x11_test_window.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

// Plays on a device of the virtual sound card, for as long as it exists.
class Player {
 public:
  Player(const std::string& device, double frequency) {
    EnsureGStreamerStarted();
    const std::string description =
        "audiotestsrc samplesperbuffer=480 volume=0.5 freq=" + std::to_string(frequency) +
        " ! audio/x-raw,rate=48000,channels=2 ! pulsesink buffer-time=30000 latency-time=10000 "
        "device=" + device;
    pipeline_.reset(
        GST_ELEMENT(gst_object_ref_sink(gst_parse_launch(description.c_str(), nullptr))));
    gst_element_set_state(pipeline_.get(), GST_STATE_PAUSED);
    gst_element_get_state(pipeline_.get(), nullptr, nullptr, 5 * GST_SECOND);
  }
  ~Player() { gst_element_set_state(pipeline_.get(), GST_STATE_NULL); }

  void Play() { gst_element_set_state(pipeline_.get(), GST_STATE_PLAYING); }

 private:
  GstElementPtr pipeline_;
};

// Connects this process to another sound server.
class ScopedPulseServer {
 public:
  explicit ScopedPulseServer(const std::string& address) : previous_(std::getenv("PULSE_SERVER")) {
    setenv("PULSE_SERVER", address.c_str(), 1);
  }
  ~ScopedPulseServer() { setenv("PULSE_SERVER", previous_.c_str(), 1); }

 private:
  const std::string previous_;
};

// A sound server that can go away.
class Server {
 public:
  explicit Server(const std::string& socket) {
    const char* custom = std::getenv("DSR_TEST_PULSEAUDIO");
    const std::string program = custom ? custom : "pulseaudio";
    const std::string protocol = "module-native-protocol-unix auth-anonymous=1 socket=" + socket;
    std::vector<std::string> arguments{program,
                                       "-n",
                                       "--daemonize=no",
                                       "--use-pid-file=no",
                                       "--exit-idle-time=-1",
                                       "--log-level=error",
                                       "--log-target=null",
                                       "-L",
                                       protocol,
                                       "-L",
                                       "module-null-sink rate=48000 norewinds=1"};
    std::vector<char*> raw;
    for (std::string& argument : arguments) raw.push_back(argument.data());
    raw.push_back(nullptr);
    // Only one server can have its name on D-Bus.
    std::string no_bus = "DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent";
    std::vector<char*> environment{no_bus.data()};
    for (char** variable = environ; *variable; ++variable) {
      if (!std::string_view(*variable).starts_with("DBUS_SESSION")) {
        environment.push_back(*variable);
      }
    }
    environment.push_back(nullptr);
    EXPECT_EQ(posix_spawnp(&process_, raw[0], nullptr, nullptr, raw.data(), environment.data()), 0);
    for (int i = 0; i < 100 && !std::filesystem::exists(socket); ++i) {
      std::this_thread::sleep_for(20ms);
    }
  }
  ~Server() {
    if (process_ <= 0) return;  // Did not start; 0 would mean all of us.
    kill(process_, SIGTERM);
    waitpid(process_, nullptr, 0);
  }

 private:
  pid_t process_ = 0;
};

// A second microphone, which hears what is played on "speakers".
class UsbMicrophone {
 public:
  UsbMicrophone() {
    FILE* output = popen(
        "pactl load-module module-remap-source source_name=usb master=speakers.monitor", "r");
    if (!output || std::fscanf(output, "%u", &module_) != 1) ADD_FAILURE() << "pactl failed";
    if (output) pclose(output);
  }
  ~UsbMicrophone() {
    const std::string command = "pactl unload-module " + std::to_string(module_);
    EXPECT_EQ(std::system(command.c_str()), 0);
  }

 private:
  unsigned module_ = 0;
};

class PulseAudioTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("DSR_TEST_PULSE")) {
      GTEST_SKIP() << "Run linux/test/run_tests.sh with pulseaudio installed.";
    }
  }

  // The loudest sample that |source| records in |time|.
  static float Peak(PulseAudioSource& source, std::chrono::milliseconds time) {
    std::atomic<float> peak = 0;
    source.Start(
        [&](const AudioPacket& packet) {
          for (uint32_t i = 0; i < packet.frames * 2; ++i) {
            peak = std::max(peak.load(), std::abs(packet.samples[i]));
          }
        },
        nullptr);
    std::this_thread::sleep_for(time);
    source.Stop();
    return peak;
  }

  // Waits up to 5 s: a loaded computer takes its time.
  template <typename Condition>
  static bool Becomes(Condition condition) {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!condition()) {
      if (std::chrono::steady_clock::now() > deadline) return false;
      std::this_thread::sleep_for(10ms);
    }
    return true;
  }

  static ErrorCode CreateError(const AudioCaptureOptions& options) {
    try {
      CreatePulseAudioSources(options, PulseAudioDeviceProvider());
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
    return ErrorCode::kRecordingFailed;
  }
};

class PulseAudioRecordingTest : public X11Test {
 protected:
  void SetUp() override {
    X11Test::SetUp();
    if (!std::getenv("DSR_TEST_PULSE")) GTEST_SKIP() << "Needs a virtual sound card.";
  }

  static std::unique_ptr<IRecordingSession> Create(const RecordingOptions& options) {
    return X11SessionFactory(std::make_shared<RandrMonitorProvider>(),
                             [](const AudioCaptureOptions& audio) {
                               return CreatePulseAudioSources(audio, PulseAudioDeviceProvider());
                             })
        .Create(options);
  }

  // A window turns white while a tone starts to play: both must be at the same
  // time in the file. With |pause|, another tone is played during a pause and
  // must not be in the file.
  void CheckSync(bool pause) {
    const TempDir dir;
    X11TestWindow window(0, 0, 320, 240, {0, 0, 0});
    RecordingOptions options;
    options.output_path = dir.File("video.mp4");
    options.fps = 60;
    options.source = WindowTarget{window.id()};
    options.audio = AudioCaptureOptions{true, std::nullopt, ""};
    Player player("speakers", 1000);
    auto session = Create(options);
    session->Start(options, nullptr, nullptr);
    std::this_thread::sleep_for(1s);
    if (pause) {
      session->Pause();
      {
        Player left_out("speakers", 1000);
        left_out.Play();
        std::this_thread::sleep_for(300ms);
      }
      std::this_thread::sleep_for(400ms);
      session->Resume();
      std::this_thread::sleep_for(500ms);
    }
    const int64_t before = MonotonicNowHns();
    window.SetColor({255, 255, 255});
    const int64_t shown = MonotonicNowHns();
    player.Play();
    const int64_t played = MonotonicNowHns();
    std::printf("[ measured ] color %.1f ms, play %.1f ms\n",
                static_cast<double>(shown - before) / 1e4,
                static_cast<double>(played - shown) / 1e4);
    std::this_thread::sleep_for(700ms);
    const RecordingSummary summary = session->Stop();

    const DecodedVideo video = DecodeMp4(options.output_path);
    double flash = -1;
    for (const DecodedFrame& frame : video.frames) {
      if (frame.picture.At(160, 120).g > 128) {
        flash = frame.seconds;
        break;
      }
    }
    const DecodedAudio audio = DecodeAudio(options.output_path);
    const double tone = audio.FindTone(1000);
    std::printf("[ measured ] flash at %.3f s, tone at %.3f s: audio %+.0f ms\n", flash, tone,
                (tone - flash) * 1000);
    ASSERT_GT(flash, 0);
    // Includes the time the player takes to start.
    EXPECT_NEAR(tone, flash, 0.1);
    EXPECT_NEAR(audio.seconds(), static_cast<double>(summary.duration_hns) / 1e7, 0.05);
  }
};

}  // namespace

TEST_F(PulseAudioTest, ListsMicrophonesButNotOutputs) {
  const auto devices = PulseAudioDeviceProvider().List();
  ASSERT_EQ(devices.size(), 1u);
  EXPECT_EQ(devices[0].id, "microphone");
  EXPECT_EQ(devices[0].name, "Microphone");
}

TEST_F(PulseAudioTest, RecordsWhatIsPlayed) {
  Player player("speakers", 1000);
  player.Play();
  PulseAudioSource system(PulseAudioSource::kSystemOutput);
  EXPECT_NEAR(Peak(system, 500ms), 0.5, 0.05);
  PulseAudioSource microphone("microphone");
  EXPECT_LT(Peak(microphone, 300ms), 0.01);
}

TEST_F(PulseAudioTest, PacketsFollowOnWithoutGaps) {
  PulseAudioSource source(PulseAudioSource::kSystemOutput);
  std::vector<int64_t> late;
  uint64_t frames = 0;
  int64_t first = 0;
  int64_t last = 0;
  source.Start(
      [&](const AudioPacket& packet) {
        if (packet.frames == 0) return;
        if (frames == 0) first = packet.time_hns;
        frames += packet.frames;
        last = packet.time_hns + int64_t{packet.frames} * 10'000'000 / 48000;
        late.push_back(MonotonicNowHns() - last);
      },
      nullptr);
  std::this_thread::sleep_for(2s);
  source.Stop();
  ASSERT_GT(late.size(), 100u);
  EXPECT_NEAR(static_cast<double>(last - first) / 1e7, static_cast<double>(frames) / 48000, 0.03);
  for (const int64_t hns : late) EXPECT_GE(hns, 0);  // Never from the future.
}

TEST_F(PulseAudioTest, UnknownDevicesAreRejected) {
  EXPECT_EQ(CreateError({false, MicrophoneOptions{"no-such-device"}, ""}),
            ErrorCode::kAudioDeviceNotFound);
  // What an output device plays is not a microphone.
  EXPECT_EQ(CreateError({false, MicrophoneOptions{"speakers.monitor"}, ""}),
            ErrorCode::kAudioDeviceNotFound);
  PulseAudioSource gone("no-such-device", WhenUnplugged::kSilence);
  try {
    gone.Start([](const AudioPacket&) {}, nullptr);
    FAIL() << "should have thrown";
  } catch (const RecorderErrorException& e) {
    EXPECT_EQ(e.error().code, ErrorCode::kAudioUnavailable);
  }
}

TEST_F(PulseAudioTest, RecordsNoOtherMicrophoneInsteadOfAnUnpluggedOne) {
  std::optional<UsbMicrophone> usb(std::in_place);
  Player voice("voice", 3000);  // Only the other microphone hears it.
  voice.Play();
  for (const WhenUnplugged mode : {WhenUnplugged::kFollowServer, WhenUnplugged::kSilence}) {
    if (!usb) usb.emplace();
    PulseAudioSource source("usb", mode);
    std::atomic<float> peak = 0;
    source.Start(
        [&](const AudioPacket& packet) {
          for (uint32_t i = 0; i < packet.frames * 2; ++i) {
            peak = std::max(peak.load(), std::abs(packet.samples[i]));
          }
        },
        nullptr);
    std::this_thread::sleep_for(300ms);
    EXPECT_LT(peak, 0.01f);
    usb.reset();
    std::this_thread::sleep_for(100ms);  // Until the server has told us.
    peak = 0;
    if (mode == WhenUnplugged::kFollowServer) {
      EXPECT_TRUE(Becomes([&] { return peak > 0.4f; }));
      continue;
    }
    std::this_thread::sleep_for(1200ms);  // It tries again twice.
    EXPECT_LT(peak, 0.01f);

    usb.emplace();
    Player speakers("speakers", 1000);
    speakers.Play();
    EXPECT_TRUE(Becomes([&] { return peak > 0.4f; }));  // Recorded again.
    source.Stop();
  }
}

TEST_F(PulseAudioTest, RecordsAgainWhenTheServerIsBack) {
  const TempDir dir;
  const std::string address = "unix:" + dir.File("native");
  const ScopedPulseServer use(address);
  std::optional<Server> server(std::in_place, dir.File("native"));
  PulseAudioSource source(PulseAudioSource::kSystemOutput);
  std::atomic<int> packets = 0;
  std::atomic<int> heartbeats = 0;
  std::atomic<int64_t> last = 0;
  source.Start(
      [&](const AudioPacket& packet) {
        ++(packet.frames ? packets : heartbeats);
        if (packet.frames) last = packet.time_hns;
      },
      nullptr);
  EXPECT_TRUE(Becomes([&] { return packets > 0; }));

  server.reset();
  std::this_thread::sleep_for(300ms);
  packets = 0;
  heartbeats = 0;
  std::this_thread::sleep_for(700ms);
  EXPECT_EQ(packets, 0);
  EXPECT_GT(heartbeats, 0);  // Silence instead.

  server.emplace(dir.File("native"));
  // Recorded again, with the right time.
  EXPECT_TRUE(Becomes([&] { return MonotonicNowHns() - last < 3'000'000; }));
  source.Stop();
}

TEST_F(PulseAudioRecordingTest, SystemAudioIsInSync) { CheckSync(false); }
TEST_F(PulseAudioRecordingTest, StaysInSyncAfterAPause) { CheckSync(true); }

TEST_F(PulseAudioRecordingTest, MixesTheMicrophoneAndAlsoWritesAnAudioFile) {
  const TempDir dir;
  RecordingOptions options;
  options.output_path = dir.File("video.mp4");
  options.fps = 30;
  options.audio = AudioCaptureOptions{true, MicrophoneOptions{""}, dir.File("sound.wav")};
  Player speakers("speakers", 1000);
  Player voice("voice", 3000);
  auto session = Create(options);
  session->Start(options, nullptr, nullptr);
  std::this_thread::sleep_for(300ms);
  const int64_t first = MonotonicNowHns();
  speakers.Play();
  std::this_thread::sleep_for(500ms);
  const int64_t second = MonotonicNowHns();
  voice.Play();
  std::this_thread::sleep_for(700ms);
  const int64_t end = MonotonicNowHns();
  const RecordingSummary summary = session->Stop();
  // Start() returns some time after the recording began, so count from its end.
  const auto expected = [&](int64_t played) {
    return static_cast<double>(summary.duration_hns - (end - played)) / 1e7;
  };
  for (const std::string& path : {options.output_path, options.audio->separate_audio_path}) {
    const DecodedAudio audio = DecodeAudio(path);
    EXPECT_NEAR(audio.FindTone(1000), expected(first), 0.1) << path;
    EXPECT_NEAR(audio.FindTone(3000), expected(second), 0.1) << path;
    EXPECT_NEAR(audio.seconds(), static_cast<double>(summary.duration_hns) / 1e7, 0.05) << path;
  }
  EXPECT_GE(CountMp4Frames(options.output_path), 30u);  // Of 45.
}

}  // namespace test
}  // namespace desktop_screen_recorder
