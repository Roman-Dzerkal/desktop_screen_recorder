#include "src/channel_handler.h"

#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "src/channel_codec.h"
#include "src/main_context_dispatcher.h"
#include "test/fake_providers.h"
#include "test/fake_recording_session.h"
#include "test/fake_screenshot.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// A reference-counted FlValue that is easy to build and read in tests.
class Value {
 public:
  Value() : Value(fl_value_new_null()) {}
  Value(bool value) : Value(fl_value_new_bool(value)) {}
  Value(int value) : Value(fl_value_new_int(value)) {}
  Value(int64_t value) : Value(fl_value_new_int(value)) {}
  Value(const char* value) : Value(fl_value_new_string(value)) {}
  static Value Ref(FlValue* value) {
    return Value(value ? fl_value_ref(value) : fl_value_new_null());
  }
  static Value Map(std::initializer_list<std::pair<const char*, Value>> entries) {
    Value map(fl_value_new_map());
    for (const auto& [key, value] : entries) map.Set(key, value);
    return map;
  }

  // Replaces |key|. Maps are shared between copies.
  Value& Set(const char* key, const Value& value) {
    fl_value_set_string(get(), key, value.get());
    return *this;
  }

  FlValue* get() const { return value_.get(); }
  bool IsNull() const { return fl_value_get_type(get()) == FL_VALUE_TYPE_NULL; }
  bool IsMap() const { return fl_value_get_type(get()) == FL_VALUE_TYPE_MAP; }
  size_t size() const { return fl_value_get_length(get()); }
  Value at(size_t index) const { return Ref(fl_value_get_list_value(get(), index)); }
  Value at(const char* key) const {
    FlValue* value = fl_value_lookup_string(get(), key);
    EXPECT_NE(value, nullptr) << "No key " << key;
    return Ref(value);
  }
  std::string str() const {
    const bool ok = fl_value_get_type(get()) == FL_VALUE_TYPE_STRING;
    return ok ? fl_value_get_string(get()) : "<not a string>";
  }
  int64_t integer() const {
    const bool ok = fl_value_get_type(get()) == FL_VALUE_TYPE_INT;
    return ok ? fl_value_get_int(get()) : -999;
  }
  bool boolean() const {
    EXPECT_EQ(fl_value_get_type(get()), FL_VALUE_TYPE_BOOL);
    return fl_value_get_type(get()) == FL_VALUE_TYPE_BOOL && fl_value_get_bool(get());
  }

 private:
  explicit Value(FlValue* value) : value_(value, fl_value_unref) {}
  std::shared_ptr<FlValue> value_;
};

struct Reply {
  bool success = false;
  bool not_implemented = false;
  Value value;
  std::string error_code;
  Value details;
};

struct Events {
  std::vector<Value> values;
  std::vector<RecorderError> errors;
  bool wrong_thread = false;
};

// Collects events; all of them must arrive on the UI (test) thread.
class CollectingSink final : public IEventSink {
 public:
  explicit CollectingSink(std::shared_ptr<Events> events) : events_(std::move(events)) {}
  void Send(FlValue* event) override {
    events_->wrong_thread |= std::this_thread::get_id() != thread_;
    events_->values.push_back(Value::Ref(event));
  }
  void SendError(const RecorderError& error) override {
    events_->wrong_thread |= std::this_thread::get_id() != thread_;
    events_->errors.push_back(error);
  }

 private:
  std::shared_ptr<Events> events_;
  std::thread::id thread_ = std::this_thread::get_id();
};

class ChannelHandlerTest : public ::testing::Test {
 protected:
  ChannelHandlerTest()
      : handler_(std::make_unique<ChannelHandler>(
            std::make_unique<MainContextDispatcher>(context_),
            std::make_unique<CollectingSink>(events_),
            Backend{capabilities_, monitors_, windows_, audio_devices_, screenshots_,
                    FakeFactory(control_), [this] { ++cancelled_; }})) {}

  ~ChannelHandlerTest() override {
    handler_.reset();
    g_main_context_unref(context_);
    EXPECT_FALSE(events_->wrong_thread);
  }

  // Runs the UI thread's loop until |condition| holds, for up to 5 seconds.
  bool RunUntil(const std::function<bool()>& condition) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!condition()) {
      if (std::chrono::steady_clock::now() > deadline) return false;
      if (!g_main_context_iteration(context_, FALSE)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
    return true;
  }

  Reply Call(const char* method, const Value& arguments = Value()) {
    std::optional<Reply> reply;
    int replies = 0;
    const auto thread = std::this_thread::get_id();
    handler_->HandleMethodCall(method, arguments.get(), [&](FlMethodResponse* response) {
      ++replies;
      EXPECT_EQ(std::this_thread::get_id(), thread) << "Replies belong on the UI thread";
      reply.emplace();
      if (FL_IS_METHOD_SUCCESS_RESPONSE(response)) {
        reply->success = true;
        reply->value = Value::Ref(
            fl_method_success_response_get_result(FL_METHOD_SUCCESS_RESPONSE(response)));
      } else if (FL_IS_METHOD_ERROR_RESPONSE(response)) {
        auto* error = FL_METHOD_ERROR_RESPONSE(response);
        reply->error_code = fl_method_error_response_get_code(error);
        reply->details = Value::Ref(fl_method_error_response_get_details(error));
      } else {
        reply->not_implemented = true;
      }
    });
    EXPECT_TRUE(RunUntil([&] { return reply.has_value(); })) << method << " got no reply";
    EXPECT_EQ(replies, 1);
    return reply.value_or(Reply{});
  }

  std::string State() { return Call("getState").value.str(); }

  static Value StartArgs(const char* path = "/v/a.mp4", int fps = 30) {
    return Value::Map({{"outputPath", path}, {"fps", fps}});
  }
  static Value Monitor(const Value& id) {
    return Value::Map({{"type", "monitor"}, {"monitorId", id}});
  }
  static Value Window(const Value& id) {
    return Value::Map({{"type", "window"}, {"windowId", id}});
  }
  static Value Region(const Value& monitor, const Value& x, const Value& y, const Value& width,
                      const Value& height) {
    return Value::Map({{"type", "region"}, {"monitorId", monitor}, {"x", x}, {"y", y},
                       {"width", width}, {"height", height}});
  }

  // Starts and stops a recording; returns the options the factory got.
  RecordingOptions Record(const Value& arguments) {
    const Reply start = Call("startRecording", arguments);
    EXPECT_TRUE(start.success) << start.error_code;
    const RecordingOptions options = control_->last_options;
    EXPECT_TRUE(Call("stopRecording").success);
    return options;
  }

  std::string StartError(const Value& arguments) {
    return Call("startRecording", arguments).error_code;
  }

  GMainContext* context_ = g_main_context_new();
  std::shared_ptr<Events> events_ = std::make_shared<Events>();
  std::shared_ptr<FakeSessionControl> control_ = std::make_shared<FakeSessionControl>();
  Capabilities capabilities_{.windows = true, .system_picker = true};
  int cancelled_ = 0;
  std::shared_ptr<FakeMonitorProvider> monitors_ = std::make_shared<FakeMonitorProvider>();
  std::shared_ptr<FakeWindowProvider> windows_ = std::make_shared<FakeWindowProvider>();
  std::shared_ptr<FakeAudioDeviceProvider> audio_devices_ =
      std::make_shared<FakeAudioDeviceProvider>();
  std::shared_ptr<FakeScreenshotTaker> screenshots_ = std::make_shared<FakeScreenshotTaker>();
  std::unique_ptr<ChannelHandler> handler_;
};

Value FileArg(const char* path) { return Value::Map({{"type", "file"}, {"path", path}}); }
Value ClipboardArg() { return Value::Map({{"type", "clipboard"}}); }

Value ScreenshotArgs(const Value& destination) {
  return Value::Map({{"source", Value::Map({{"type", "window"}, {"windowId", 77}})},
                     {"destination", destination},
                     {"format", "webp"},
                     {"quality", 55},
                     {"showCursor", false},
                     {"resolution", "p1080"}});
}

}  // namespace

TEST_F(ChannelHandlerTest, StartGetStateStop) {
  EXPECT_EQ(State(), "idle");
  const Reply start = Call("startRecording", StartArgs("/Видео/a.mp4"));
  EXPECT_TRUE(start.success);
  EXPECT_TRUE(start.value.IsNull());
  EXPECT_EQ(State(), "recording");

  const Reply stop = Call("stopRecording");
  ASSERT_TRUE(stop.success) << stop.error_code;
  EXPECT_EQ(stop.value.at("path").str(), "/Видео/a.mp4");
  EXPECT_EQ(stop.value.at("durationMicros").integer(), 2'000'000);
  EXPECT_EQ(stop.value.at("width").integer(), 1920);
  EXPECT_EQ(stop.value.at("height").integer(), 1080);
  EXPECT_EQ(stop.value.at("endReason").str(), "stopRequested");
  EXPECT_TRUE(stop.value.at("audioPath").IsNull());
  EXPECT_EQ(State(), "idle");
}

TEST_F(ChannelHandlerTest, ResultTellsWhichEncoderWasUsed) {
  control_->summary.encoder = {true, "vah264enc"};
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  Value encoder = Call("stopRecording").value.at("encoder");
  EXPECT_TRUE(encoder.at("hardware").boolean());
  EXPECT_EQ(encoder.at("name").str(), "vah264enc");

  control_->summary.encoder = {false, ""};
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  encoder = Call("stopRecording").value.at("encoder");
  EXPECT_FALSE(encoder.at("hardware").boolean());
  EXPECT_TRUE(encoder.at("name").IsNull()) << "An encoder without a name sends null";
}

TEST_F(ChannelHandlerTest, PauseAndResumeRecording) {
  EXPECT_EQ(Call("pauseRecording").error_code, "notRecording");
  EXPECT_EQ(Call("resumeRecording").error_code, "notPaused");
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  EXPECT_TRUE(Call("pauseRecording").success);
  EXPECT_EQ(State(), "paused");
  EXPECT_EQ(Call("pauseRecording").error_code, "notRecording");
  EXPECT_TRUE(Call("resumeRecording").success);
  EXPECT_EQ(State(), "recording");
  ASSERT_TRUE(Call("pauseRecording").success);
  EXPECT_TRUE(Call("stopRecording").success) << "A paused recording can be stopped";
  EXPECT_EQ(State(), "idle");
}

TEST_F(ChannelHandlerTest, ErrorsUseDartErrorCodes) {
  EXPECT_EQ(StartError(Value()), "invalidOutputPath");
  EXPECT_EQ(StartError(StartArgs("a.mp4", 25)), "invalidFps");
  EXPECT_EQ(StartError(Value::Map({{"outputPath", "a.mp4"}})), "invalidFps");
  EXPECT_EQ(StartError(Value::Map({{"outputPath", 5}, {"fps", 30}})), "invalidOutputPath");
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording");

  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  EXPECT_EQ(StartError(StartArgs()), "alreadyRecording");

  control_->stop_error = RecorderError{ErrorCode::kFinalizationFailed, "disk full", ENOSPC};
  const Reply stop = Call("stopRecording");
  EXPECT_EQ(stop.error_code, "finalizationFailed");
  ASSERT_TRUE(stop.details.IsMap());
  EXPECT_EQ(stop.details.at("errno").integer(), ENOSPC);
  EXPECT_EQ(State(), "error");
}

TEST_F(ChannelHandlerTest, ErrorFromTheFactoryReachesDart) {
  control_->create_error = RecorderError{ErrorCode::kMonitorNotFound, "unplugged", std::nullopt};
  const Reply reply = Call("startRecording", StartArgs());
  EXPECT_EQ(reply.error_code, "monitorNotFound");
  EXPECT_TRUE(reply.details.IsNull());
  EXPECT_EQ(State(), "error");
}

TEST_F(ChannelHandlerTest, GetCapabilitiesReturnsAMapOfFlags) {
  const Reply reply = Call("getCapabilities");
  ASSERT_TRUE(reply.success);
  for (const char* key : {"windows", "systemPicker"}) {
    EXPECT_TRUE(reply.value.at(key).boolean()) << key;
  }
  for (const char* key : {"monitors", "regions", "audio", "screenshots", "hardwareEncoder"}) {
    EXPECT_FALSE(reply.value.at(key).boolean()) << key;
  }
}

TEST_F(ChannelHandlerTest, GetMonitorsReturnsMonitorMaps) {
  const Reply reply = Call("getMonitors");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ(reply.value.size(), 2u);
  const Value primary = reply.value.at(size_t{0});
  EXPECT_EQ(primary.at("id").str(), "DP-1");
  EXPECT_EQ(primary.at("name").str(), "Primary Display");
  EXPECT_EQ(primary.at("width").integer(), 3840);
  EXPECT_EQ(primary.at("height").integer(), 2160);
  EXPECT_TRUE(primary.at("isPrimary").boolean());
  const Value second = reply.value.at(1);
  EXPECT_EQ(second.at("x").integer(), -1920);
  EXPECT_EQ(second.at("y").integer(), 120);
  EXPECT_EQ(second.at("name").str(), "");
  EXPECT_FALSE(second.at("isPrimary").boolean());

  monitors_->items.clear();
  const Reply empty = Call("getMonitors");
  ASSERT_TRUE(empty.success);
  EXPECT_EQ(empty.value.size(), 0u);
}

TEST_F(ChannelHandlerTest, GetWindowsReturnsWindowMaps) {
  const Reply reply = Call("getWindows");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ(reply.value.size(), 2u);
  const Value first = reply.value.at(size_t{0});
  EXPECT_EQ(first.at("id").integer(), 0x2000007);
  EXPECT_EQ(first.at("title").str(), "Заметки");
  EXPECT_EQ(first.at("processName").str(), "gedit");
  EXPECT_EQ(first.at("x").integer(), -8);
  EXPECT_EQ(first.at("y").integer(), 100);
  EXPECT_EQ(first.at("width").integer(), 1200);
  EXPECT_EQ(first.at("height").integer(), 800);
  EXPECT_FALSE(first.at("isMinimized").boolean());
  EXPECT_TRUE(reply.value.at(1).at("isMinimized").boolean());
}

TEST_F(ChannelHandlerTest, GetAudioDevicesReturnsDeviceMaps) {
  const Reply reply = Call("getAudioDevices");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ(reply.value.size(), 2u);
  const Value first = reply.value.at(size_t{0});
  EXPECT_EQ(first.at("id").str(), "alsa_input.usb-mic");
  EXPECT_EQ(first.at("name").str(), "Microphone (USB Audio)");
  EXPECT_TRUE(first.at("isDefault").boolean());
  EXPECT_EQ(reply.value.at(1).at("name").str(), "Headset é");
  EXPECT_FALSE(reply.value.at(1).at("isDefault").boolean());
}

TEST_F(ChannelHandlerTest, ProviderErrorsReachDart) {
  const RecorderError error{ErrorCode::kUnsupportedPlatform, "Wayland", std::nullopt};
  monitors_->error = windows_->error = audio_devices_->error = error;
  for (const char* method : {"getMonitors", "getWindows", "getAudioDevices"}) {
    EXPECT_EQ(Call(method).error_code, "unsupportedPlatform") << method;
  }
}

TEST_F(ChannelHandlerTest, PassesTheMonitorId) {
  const auto monitor_id = [](const RecordingOptions& options) {
    const auto* target = std::get_if<MonitorTarget>(&options.source);
    return target ? target->monitor_id : "<not a monitor>";
  };
  EXPECT_EQ(monitor_id(Record(StartArgs().Set("source", Monitor("HDMI-1")))), "HDMI-1");
  // A null id, a null source and an absent source mean the primary monitor.
  EXPECT_EQ(monitor_id(Record(StartArgs().Set("source", Monitor(Value())))), "");
  EXPECT_EQ(monitor_id(Record(StartArgs().Set("source", Value()))), "");
  EXPECT_EQ(monitor_id(Record(StartArgs())), "");
}

TEST_F(ChannelHandlerTest, PassesTheWindow) {
  const RecordingOptions options =
      Record(StartArgs().Set("source", Window(int64_t{0x2000007})));
  const auto* window = std::get_if<WindowTarget>(&options.source);
  ASSERT_NE(window, nullptr);
  EXPECT_EQ(window->window, 0x2000007u);
}

TEST_F(ChannelHandlerTest, PassesTheRegion) {
  RecordingOptions options =
      Record(StartArgs().Set("source", Region("HDMI-1", 10, 20, 300, 200)));
  const auto* region = std::get_if<RegionTarget>(&options.source);
  ASSERT_NE(region, nullptr);
  EXPECT_EQ(region->monitor_id, "HDMI-1");
  EXPECT_EQ(region->rect.x, 10u);
  EXPECT_EQ(region->rect.y, 20u);
  EXPECT_EQ(region->rect.width, 300u);
  EXPECT_EQ(region->rect.height, 200u);

  options = Record(StartArgs().Set("source", Region(Value(), 0, 0, 2, 2)));
  EXPECT_EQ(std::get<RegionTarget>(options.source).monitor_id, "");
}

TEST_F(ChannelHandlerTest, PassesTheSystemPicker) {
  for (const bool reuse : {false, true}) {
    const RecordingOptions options = Record(Value::Map(
        {{"outputPath", "/v/a.mp4"},
         {"fps", 30},
         {"source", Value::Map({{"type", "systemPicker"}, {"reuseSelection", reuse}})}}));
    const auto* target = std::get_if<SystemPickerTarget>(&options.source);
    ASSERT_NE(target, nullptr);
    EXPECT_EQ(target->reuse_selection, reuse);
  }
}

TEST_F(ChannelHandlerTest, DestructionEndsAnOpenDialog) {
  EXPECT_EQ(cancelled_, 0);
  handler_.reset();
  EXPECT_EQ(cancelled_, 1);
}

TEST_F(ChannelHandlerTest, InvalidSourcesAreRejected) {
  const auto error = [this](const Value& source) {
    return StartError(StartArgs().Set("source", source));
  };
  EXPECT_EQ(error(Monitor(42)), "monitorNotFound");
  EXPECT_EQ(error(Monitor("")), "monitorNotFound");
  for (const Value& id : {Value(0), Value("1"), Value()}) {
    EXPECT_EQ(error(Window(id)), "windowNotFound");
  }
  for (const Value& bad : {Value(-1), Value(), Value("10"), Value(int64_t{1} << 40)}) {
    EXPECT_EQ(error(Region(Value(), 0, bad, 10, 10)), "invalidRegion");
  }
  EXPECT_EQ(error(Region("", 0, 0, 10, 10)), "monitorNotFound");
  EXPECT_EQ(error("monitor"), "captureUnavailable");
  EXPECT_EQ(error(Value::Map({})), "captureUnavailable");
  EXPECT_EQ(error(Value::Map({{"type", "hologram"}})), "captureUnavailable");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(ChannelHandlerTest, PassesCursorBorderAndEncoderFlags) {
  RecordingOptions options = Record(StartArgs());
  EXPECT_TRUE(options.show_cursor) << "Absent means shown";
  EXPECT_TRUE(options.show_border) << "Absent means shown";
  EXPECT_FALSE(options.hardware_encoder) << "Absent means software";

  options = Record(StartArgs()
                       .Set("showCursor", false)
                       .Set("showBorder", false)
                       .Set("hardwareEncoder", true));
  EXPECT_FALSE(options.show_cursor);
  EXPECT_FALSE(options.show_border);
  EXPECT_TRUE(options.hardware_encoder);
}

TEST_F(ChannelHandlerTest, PassesQualityAndResolution) {
  const std::pair<const char*, VideoQuality> qualities[] = {
      {"low", VideoQuality::kLow},
      {"medium", VideoQuality::kMedium},
      {"high", VideoQuality::kHigh},
      {"ultra", VideoQuality::kMedium},  // Unknown names fall back to medium.
  };
  for (const auto& [name, quality] : qualities) {
    EXPECT_EQ(Record(StartArgs().Set("quality", name)).quality, quality) << name;
  }
  const std::pair<const char*, VideoResolution> resolutions[] = {
      {"original", VideoResolution::kOriginal}, {"p720", VideoResolution::kP720},
      {"p1080", VideoResolution::kP1080},       {"p1440", VideoResolution::kP1440},
      {"p2160", VideoResolution::kP2160},
      {"p4320", VideoResolution::kOriginal},  // Unknown names keep the size.
  };
  for (const auto& [name, resolution] : resolutions) {
    EXPECT_EQ(Record(StartArgs().Set("resolution", name)).resolution, resolution) << name;
  }
  const RecordingOptions defaults = Record(StartArgs());
  EXPECT_EQ(defaults.quality, VideoQuality::kMedium);
  EXPECT_EQ(defaults.resolution, VideoResolution::kOriginal);
}

TEST_F(ChannelHandlerTest, PassesAudioOptions) {
  EXPECT_FALSE(Record(StartArgs().Set("audio", Value())).audio.has_value());

  auto audio = Record(StartArgs().Set("audio", Value::Map({{"systemAudio", true},
                                                           {"microphone", Value()},
                                                           {"separateAudioPath", Value()}})))
                   .audio;
  ASSERT_TRUE(audio.has_value());
  EXPECT_TRUE(audio->system_audio);
  EXPECT_FALSE(audio->microphone.has_value());
  EXPECT_EQ(audio->separate_audio_path, "");

  audio = Record(StartArgs().Set("audio",
                                 Value::Map({{"systemAudio", true},
                                             {"microphone", Value::Map({{"deviceId", "mic-é"}})}})))
              .audio;
  ASSERT_TRUE(audio && audio->microphone);
  EXPECT_TRUE(audio->system_audio);
  EXPECT_EQ(audio->microphone->device_id, "mic-é");

  audio = Record(StartArgs().Set("audio",
                                 Value::Map({{"systemAudio", false},
                                             {"microphone", Value::Map({{"deviceId", Value()}})}})))
              .audio;
  ASSERT_TRUE(audio && audio->microphone);
  EXPECT_FALSE(audio->system_audio);
  EXPECT_EQ(audio->microphone->device_id, "") << "Null means the default microphone";
}

TEST_F(ChannelHandlerTest, SeparateAudioPathIsPassedAndReturned) {
  ASSERT_TRUE(Call("startRecording",
                   StartArgs().Set("audio", Value::Map({{"systemAudio", true},
                                                        {"separateAudioPath", "/Звук/a.wav"}})))
                  .success);
  EXPECT_EQ(control_->last_options.audio->separate_audio_path, "/Звук/a.wav");
  EXPECT_EQ(Call("stopRecording").value.at("audioPath").str(), "/Звук/a.wav");
}

TEST_F(ChannelHandlerTest, InvalidAudioOptionsAreRejected) {
  const auto error = [this](const Value& audio) {
    return StartError(StartArgs().Set("audio", audio));
  };
  EXPECT_EQ(error(Value::Map({{"microphone", Value::Map({{"deviceId", ""}})}})),
            "audioDeviceNotFound");
  EXPECT_EQ(error(Value::Map({{"microphone", "mic"}})), "audioDeviceNotFound");
  EXPECT_EQ(error(Value::Map({{"systemAudio", true}, {"separateAudioPath", ""}})),
            "invalidOutputPath");
  EXPECT_EQ(error(Value::Map({{"systemAudio", true}, {"separateAudioPath", 5}})),
            "invalidOutputPath");
  EXPECT_EQ(error(Value::Map({{"systemAudio", false}})), "audioUnavailable");
  EXPECT_EQ(error("loud"), "audioUnavailable");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(ChannelHandlerTest, SendsStatesAndAResultForEveryFinishedRecording) {
  Record(StartArgs("/v/a.mp4"));
  ASSERT_TRUE(Call("startRecording", StartArgs("/v/b.mp4")).success);
  control_->CloseSourceAsync();

  std::vector<std::string> states;
  std::vector<Value> results;
  ASSERT_TRUE(RunUntil([&] {
    states.clear();
    results.clear();
    for (const Value& event : events_->values) {
      if (event.IsMap()) {
        results.push_back(event);
      } else {
        states.push_back(event.str());
      }
    }
    return results.size() == 2;
  }));
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording")
      << "The recording already finished on its own";
  EXPECT_EQ(states, (std::vector<std::string>{"starting", "recording", "stopping", "idle",
                                              "starting", "recording", "stopping", "idle"}));
  EXPECT_EQ(results[0].at("path").str(), "/v/a.mp4");
  EXPECT_EQ(results[0].at("endReason").str(), "stopRequested");
  EXPECT_EQ(results[1].at("path").str(), "/v/b.mp4");
  EXPECT_EQ(results[1].at("endReason").str(), "sourceClosed");
  EXPECT_EQ(results[1].at("durationMicros").integer(), 2'000'000);
  EXPECT_TRUE(events_->errors.empty());
}

TEST_F(ChannelHandlerTest, FailureWhileRecordingIsSentAsAStreamError) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  control_->FailAsync({ErrorCode::kCaptureUnavailable, "monitor gone", std::nullopt});
  ASSERT_TRUE(RunUntil([&] { return !events_->errors.empty(); }));
  EXPECT_EQ(events_->errors[0].code, ErrorCode::kCaptureUnavailable);
  EXPECT_EQ(events_->values.back().str(), "error");
}

TEST_F(ChannelHandlerTest, TakeScreenshotPassesTheRequestAndReturnsTheResult) {
  screenshots_->result = {"/s/é.webp", 800, 600};
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(FileArg("/s/é.webp")));
  ASSERT_TRUE(reply.success) << reply.error_code;
  EXPECT_EQ(reply.value.at("path").str(), "/s/é.webp");
  EXPECT_EQ(reply.value.at("width").integer(), 800);
  EXPECT_EQ(reply.value.at("height").integer(), 600);

  const auto requests = screenshots_->requests();
  ASSERT_EQ(requests.size(), 1u);
  const ScreenshotRequest& request = requests.front();
  ASSERT_TRUE(std::holds_alternative<WindowTarget>(request.source));
  EXPECT_EQ(std::get<WindowTarget>(request.source).window, 77u);
  ASSERT_TRUE(std::holds_alternative<FileDestination>(request.destination));
  EXPECT_EQ(std::get<FileDestination>(request.destination).path, "/s/é.webp");
  EXPECT_EQ(request.format, ImageFormat::kWebp);
  EXPECT_EQ(request.quality, 55u);
  EXPECT_FALSE(request.show_cursor);
  EXPECT_EQ(request.resolution, VideoResolution::kP1080);
}

TEST_F(ChannelHandlerTest, TakeScreenshotDefaultsToAPngOfThePrimaryMonitor) {
  const Reply reply =
      Call("takeScreenshot", Value::Map({{"destination", ClipboardArg()}}));
  ASSERT_TRUE(reply.success) << reply.error_code;
  EXPECT_TRUE(reply.value.at("path").IsNull());
  const ScreenshotRequest request = screenshots_->requests().front();
  EXPECT_TRUE(std::holds_alternative<ClipboardDestination>(request.destination));
  EXPECT_TRUE(std::holds_alternative<MonitorTarget>(request.source));
  EXPECT_EQ(request.format, ImageFormat::kPng);
  EXPECT_EQ(request.quality, 90u);
  EXPECT_TRUE(request.show_cursor);
  EXPECT_EQ(request.resolution, VideoResolution::kOriginal);
}

TEST_F(ChannelHandlerTest, TakeScreenshotRejectsInvalidArguments) {
  const auto error = [this](const char* key, const Value& value) {
    return Call("takeScreenshot", ScreenshotArgs(ClipboardArg()).Set(key, value)).error_code;
  };
  EXPECT_EQ(error("format", "gif"), "invalidImageFormat");
  EXPECT_EQ(error("quality", 0), "invalidImageFormat");
  EXPECT_EQ(error("quality", 101), "invalidImageFormat");
  EXPECT_EQ(error("quality", "best"), "invalidImageFormat");
  EXPECT_EQ(error("destination", FileArg("")), "invalidOutputPath");
  EXPECT_EQ(error("destination", Value()), "invalidOutputPath");
  EXPECT_EQ(error("source", Monitor("")), "monitorNotFound");
  EXPECT_EQ(Call("takeScreenshot").error_code, "invalidOutputPath");
  EXPECT_TRUE(screenshots_->requests().empty());
}

TEST_F(ChannelHandlerTest, TakeScreenshotErrorsReachDart) {
  screenshots_->error = RecorderError{ErrorCode::kFileAccessDenied, "denied", EACCES};
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(FileArg("/a.webp")));
  EXPECT_EQ(reply.error_code, "fileAccessDenied");
  EXPECT_EQ(reply.details.at("errno").integer(), EACCES);
}

TEST_F(ChannelHandlerTest, TakeScreenshotWhileRecordingIsAlreadyRecording) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  EXPECT_EQ(Call("takeScreenshot", ScreenshotArgs(ClipboardArg())).error_code,
            "alreadyRecording");
  EXPECT_TRUE(screenshots_->requests().empty());
  ASSERT_TRUE(Call("stopRecording").success);
  EXPECT_TRUE(Call("takeScreenshot", ScreenshotArgs(ClipboardArg())).success);
}

TEST_F(ChannelHandlerTest, UnknownMethodIsNotImplemented) {
  EXPECT_TRUE(Call("getPlatformVersion").not_implemented);
}

TEST_F(ChannelHandlerTest, DestroyedWhileRecordingReleasesTheSession) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  handler_.reset();
  EXPECT_EQ(control_->stopped, 1);
}

}  // namespace test
}  // namespace desktop_screen_recorder
