#include <flutter/method_call.h>
#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>
#include <gtest/gtest.h>
#include <windows.h>

#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "desktop_screen_recorder_plugin.h"
#include "src/string_utils.h"
#include "test/fake_audio_device_provider.h"
#include "test/fake_monitor_provider.h"
#include "test/fake_recording_session.h"
#include "test/fake_screenshot.h"
#include "test/fake_window_provider.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using flutter::EncodableMap;
using flutter::EncodableValue;
using flutter::MethodCall;
using flutter::MethodResultFunctions;

// Runs tasks immediately on the posting thread.
class InlineDispatcher final : public IUiDispatcher {
 public:
  void Post(std::function<void()> task) override { task(); }
};

// Collects events sent to Dart. Thread-safe: the controller sends from
// background threads through the InlineDispatcher.
class RecordingSink final : public flutter::EventSink<EncodableValue> {
 public:
  std::vector<EncodableValue> events() {
    std::lock_guard lock(mutex_);
    return events_;
  }
  int ResultCount() {
    std::lock_guard lock(mutex_);
    int count = 0;
    for (const auto& event : events_) count += std::holds_alternative<EncodableMap>(event);
    return count;
  }
  int error_count() {
    std::lock_guard lock(mutex_);
    return errors_;
  }

 protected:
  void SuccessInternal(const EncodableValue* event) override {
    std::lock_guard lock(mutex_);
    events_.push_back(event ? *event : EncodableValue());
  }
  void ErrorInternal(const std::string&, const std::string&, const EncodableValue*) override {
    std::lock_guard lock(mutex_);
    ++errors_;
  }
  void EndOfStreamInternal() override {}

 private:
  std::mutex mutex_;
  std::vector<EncodableValue> events_;
  int errors_ = 0;
};

struct Reply {
  bool success = false;
  bool not_implemented = false;
  EncodableValue value;
  std::string error_code;
};

class PluginTest : public ::testing::Test {
 protected:
  PluginTest()
      : control_(std::make_shared<FakeSessionControl>()),
        monitors_(std::make_shared<FakeMonitorProvider>()),
        windows_(std::make_shared<FakeWindowProvider>()),
        audio_devices_(std::make_shared<FakeAudioDeviceProvider>()),
        screenshots_(std::make_shared<FakeScreenshotTaker>()),
        plugin_(std::make_unique<InlineDispatcher>(), monitors_, windows_, audio_devices_, screenshots_,
                FakeFactory(control_)) {}

  Reply Call(const std::string& method,
             EncodableValue arguments = EncodableValue()) {
    auto reply = std::make_shared<std::promise<Reply>>();
    plugin_.HandleMethodCall(
        MethodCall(method, std::make_unique<EncodableValue>(std::move(arguments))),
        std::make_unique<MethodResultFunctions<>>(
            [reply](const EncodableValue* value) {
              reply->set_value({true, false, value ? *value : EncodableValue(), ""});
            },
            [reply](const std::string& code, const std::string&, const EncodableValue*) {
              reply->set_value({false, false, EncodableValue(), code});
            },
            [reply] { reply->set_value({false, true, EncodableValue(), ""}); }));
    return reply->get_future().get();
  }

  static EncodableValue MonitorSource(EncodableValue id) {
    return EncodableValue(EncodableMap{
        {EncodableValue("type"), EncodableValue("monitor")},
        {EncodableValue("monitorId"), std::move(id)},
    });
  }

  static EncodableValue RegionSource(EncodableValue id, EncodableValue x, EncodableValue y,
                                     EncodableValue width, EncodableValue height) {
    return EncodableValue(EncodableMap{
        {EncodableValue("type"), EncodableValue("region")},
        {EncodableValue("monitorId"), std::move(id)},
        {EncodableValue("x"), std::move(x)},
        {EncodableValue("y"), std::move(y)},
        {EncodableValue("width"), std::move(width)},
        {EncodableValue("height"), std::move(height)},
    });
  }

  // The monitor id of a MonitorTarget; fails the test for other targets.
  static std::wstring MonitorIdOf(const RecordingOptions& options) {
    const auto* target = std::get_if<MonitorTarget>(&options.source);
    EXPECT_NE(target, nullptr);
    return target ? target->monitor_id : L"<not a monitor>";
  }

  static EncodableValue StartArgs(const std::string& path, int32_t fps) {
    return EncodableValue(EncodableMap{
        {EncodableValue("outputPath"), EncodableValue(path)},
        {EncodableValue("fps"), EncodableValue(fps)},
    });
  }

  std::shared_ptr<FakeSessionControl> control_;
  std::shared_ptr<FakeMonitorProvider> monitors_;
  std::shared_ptr<FakeWindowProvider> windows_;
  std::shared_ptr<FakeAudioDeviceProvider> audio_devices_;
  std::shared_ptr<FakeScreenshotTaker> screenshots_;
  DesktopScreenRecorderPlugin plugin_;
};

}  // namespace

TEST_F(PluginTest, StartGetStateStop) {
  // Non-ASCII path checks the UTF-8 <-> UTF-16 round trip.
  const std::string path = WideToUtf8(L"C:\\\u0412\u0438\u0434\u0435\u043e\\a.mp4");

  EXPECT_EQ(std::get<std::string>(Call("getState").value), "idle");
  EXPECT_TRUE(Call("startRecording", StartArgs(path, 30)).success);
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "recording");

  const Reply stop = Call("stopRecording");
  ASSERT_TRUE(stop.success) << stop.error_code;
  const auto& map = std::get<EncodableMap>(stop.value);
  EXPECT_EQ(std::get<std::string>(map.at(EncodableValue("path"))), path);
  EXPECT_EQ(std::get<int64_t>(map.at(EncodableValue("durationMicros"))), 2'000'000);
  EXPECT_EQ(std::get<int32_t>(map.at(EncodableValue("width"))), 1920);
  EXPECT_EQ(std::get<int32_t>(map.at(EncodableValue("height"))), 1080);
  EXPECT_TRUE(map.at(EncodableValue("audioPath")).IsNull());
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "idle");
}

TEST_F(PluginTest, ResultTellsWhichEncoderWasUsed) {
  control_->summary.encoder = {true, L"NVIDIA H.264 Encoder MFT"};
  EXPECT_TRUE(Call("startRecording", StartArgs("C:\\v\\a.mp4", 30)).success);
  const Reply stop = Call("stopRecording");
  ASSERT_TRUE(stop.success) << stop.error_code;
  const auto& encoder =
      std::get<EncodableMap>(std::get<EncodableMap>(stop.value).at(EncodableValue("encoder")));
  EXPECT_TRUE(std::get<bool>(encoder.at(EncodableValue("hardware"))));
  EXPECT_EQ(std::get<std::string>(encoder.at(EncodableValue("name"))), "NVIDIA H.264 Encoder MFT");

  // An encoder without a name sends null.
  control_->summary.encoder = {false, L""};
  EXPECT_TRUE(Call("startRecording", StartArgs("C:\\v\\a.mp4", 30)).success);
  const Reply second = Call("stopRecording");
  ASSERT_TRUE(second.success) << second.error_code;
  const auto& software =
      std::get<EncodableMap>(std::get<EncodableMap>(second.value).at(EncodableValue("encoder")));
  EXPECT_FALSE(std::get<bool>(software.at(EncodableValue("hardware"))));
  EXPECT_TRUE(software.at(EncodableValue("name")).IsNull());
}

TEST_F(PluginTest, PauseAndResumeRecording) {
  EXPECT_EQ(Call("pauseRecording").error_code, "notRecording");
  EXPECT_EQ(Call("resumeRecording").error_code, "notPaused");
  ASSERT_TRUE(Call("startRecording", StartArgs("a.mp4", 30)).success);
  EXPECT_TRUE(Call("pauseRecording").success);
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "paused");
  EXPECT_EQ(Call("pauseRecording").error_code, "notRecording");
  EXPECT_TRUE(Call("resumeRecording").success);
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "recording");
  ASSERT_TRUE(Call("pauseRecording").success);
  EXPECT_TRUE(Call("stopRecording").success) << "A paused recording can be stopped";
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "idle");
}

TEST_F(PluginTest, ErrorsUseDartErrorCodes) {
  EXPECT_EQ(Call("startRecording").error_code, "invalidOutputPath");
  EXPECT_EQ(Call("startRecording", StartArgs("a.mp4", 25)).error_code, "invalidFps");
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording");

  ASSERT_TRUE(Call("startRecording", StartArgs("a.mp4", 60)).success);
  EXPECT_EQ(Call("startRecording", StartArgs("b.mp4", 60)).error_code,
            "alreadyRecording");

  control_->stop_error =
      RecorderError{ErrorCode::kFinalizationFailed, "disk full", E_FAIL};
  EXPECT_EQ(Call("stopRecording").error_code, "finalizationFailed");
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "error");
}

TEST_F(PluginTest, GetMonitorsReturnsMonitorMaps) {
  const Reply reply = Call("getMonitors");
  ASSERT_TRUE(reply.success);
  const auto& list = std::get<flutter::EncodableList>(reply.value);
  ASSERT_EQ(list.size(), 2u);

  const auto& primary = std::get<EncodableMap>(list[0]);
  EXPECT_EQ(std::get<std::string>(primary.at(EncodableValue("id"))), "\\\\.\\DISPLAY1");
  EXPECT_EQ(std::get<std::string>(primary.at(EncodableValue("name"))), "Primary Display");
  EXPECT_EQ(std::get<int32_t>(primary.at(EncodableValue("width"))), 3840);
  EXPECT_EQ(std::get<int32_t>(primary.at(EncodableValue("height"))), 2160);
  EXPECT_TRUE(std::get<bool>(primary.at(EncodableValue("isPrimary"))));

  const auto& second = std::get<EncodableMap>(list[1]);
  EXPECT_EQ(std::get<int32_t>(second.at(EncodableValue("x"))), -1920);
  EXPECT_EQ(std::get<int32_t>(second.at(EncodableValue("y"))), 120);
  EXPECT_EQ(std::get<std::string>(second.at(EncodableValue("name"))), "");
  EXPECT_FALSE(std::get<bool>(second.at(EncodableValue("isPrimary"))));
}

TEST_F(PluginTest, GetCapabilitiesHasEverythingButTheSystemPicker) {
  const Reply reply = Call("getCapabilities");
  ASSERT_TRUE(reply.success);
  const auto& map = std::get<EncodableMap>(reply.value);
  for (const char* key :
       {"monitors", "windows", "regions", "audio", "screenshots", "hardwareEncoder"}) {
    EXPECT_TRUE(std::get<bool>(map.at(EncodableValue(key)))) << key;
  }
  EXPECT_FALSE(std::get<bool>(map.at(EncodableValue("systemPicker"))));
}

TEST_F(PluginTest, StartRecordingPassesTheSystemPicker) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] = EncodableValue(EncodableMap{
      {EncodableValue("type"), EncodableValue("systemPicker")},
      {EncodableValue("reuseSelection"), EncodableValue(true)},
  });
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  const auto* target = std::get_if<SystemPickerTarget>(&control_->last_options.source);
  ASSERT_NE(target, nullptr);
  EXPECT_TRUE(target->reuse_selection);
}

TEST_F(PluginTest, GetMonitorsWithNoMonitorsReturnsEmptyList) {
  monitors_->monitors.clear();
  const Reply reply = Call("getMonitors");
  ASSERT_TRUE(reply.success);
  EXPECT_TRUE(std::get<flutter::EncodableList>(reply.value).empty());
}

TEST_F(PluginTest, StartRecordingPassesMonitorIdToFactory) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] = MonitorSource(EncodableValue("\\\\.\\DISPLAY2"));
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_EQ(MonitorIdOf(control_->last_options), L"\\\\.\\DISPLAY2");
  ASSERT_TRUE(Call("stopRecording").success);

  // A null id, a null source and an absent source all mean the primary
  // monitor.
  for (const EncodableValue& source :
       {MonitorSource(EncodableValue()), EncodableValue()}) {
    args[EncodableValue("source")] = source;
    control_->last_options.source = MonitorTarget{L"x"};
    ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
    EXPECT_EQ(MonitorIdOf(control_->last_options), L"");
    ASSERT_TRUE(Call("stopRecording").success);
  }
  args.erase(EncodableValue("source"));
  control_->last_options.source = MonitorTarget{L"x"};
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_EQ(MonitorIdOf(control_->last_options), L"");
}

TEST_F(PluginTest, StartRecordingPassesCursorAndBorderOptions) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_TRUE(control_->last_options.show_cursor) << "Absent means shown";
  EXPECT_TRUE(control_->last_options.show_border) << "Absent means shown";
  ASSERT_TRUE(Call("stopRecording").success);

  args[EncodableValue("showCursor")] = EncodableValue(false);
  args[EncodableValue("showBorder")] = EncodableValue(false);
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_FALSE(control_->last_options.show_cursor);
  EXPECT_FALSE(control_->last_options.show_border);
}

TEST_F(PluginTest, StartRecordingPassesQuality) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  const std::pair<const char*, VideoQuality> cases[] = {
      {"low", VideoQuality::kLow},
      {"high", VideoQuality::kHigh},
      {"medium", VideoQuality::kMedium},
      {"ultra", VideoQuality::kMedium},  // Unknown names fall back to medium.
  };
  for (const auto& [name, quality] : cases) {
    SCOPED_TRACE(name);
    args[EncodableValue("quality")] = EncodableValue(name);
    ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
    EXPECT_EQ(control_->last_options.quality, quality);
    ASSERT_TRUE(Call("stopRecording").success);
  }

  args.erase(EncodableValue("quality"));
  control_->last_options.quality = VideoQuality::kHigh;
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_EQ(control_->last_options.quality, VideoQuality::kMedium) << "Absent means medium";
}

TEST_F(PluginTest, StartRecordingPassesResolution) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  const std::pair<const char*, VideoResolution> cases[] = {
      {"p720", VideoResolution::kP720},
      {"p1080", VideoResolution::kP1080},
      {"p1440", VideoResolution::kP1440},
      {"p2160", VideoResolution::kP2160},
      {"original", VideoResolution::kOriginal},
      {"p4320", VideoResolution::kOriginal},  // Unknown names keep the size.
  };
  for (const auto& [name, resolution] : cases) {
    SCOPED_TRACE(name);
    args[EncodableValue("resolution")] = EncodableValue(name);
    control_->last_options.resolution = VideoResolution::kP1080;
    if (resolution == VideoResolution::kP1080) control_->last_options.resolution = {};
    ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
    EXPECT_EQ(control_->last_options.resolution, resolution);
    ASSERT_TRUE(Call("stopRecording").success);
  }

  args.erase(EncodableValue("resolution"));
  control_->last_options.resolution = VideoResolution::kP720;
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_EQ(control_->last_options.resolution, VideoResolution::kOriginal) << "Absent means original";
}

TEST_F(PluginTest, StartRecordingPassesHardwareEncoderFlag) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_FALSE(control_->last_options.hardware_encoder) << "Absent means software";
  ASSERT_TRUE(Call("stopRecording").success);

  args[EncodableValue("hardwareEncoder")] = EncodableValue(true);
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_TRUE(control_->last_options.hardware_encoder);
}

TEST_F(PluginTest, InvalidMonitorIdIsMonitorNotFound) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] = MonitorSource(EncodableValue(42));
  EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "monitorNotFound");
  args[EncodableValue("source")] = MonitorSource(EncodableValue(""));
  EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "monitorNotFound");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(PluginTest, StartRecordingPassesRegionToFactory) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] =
      RegionSource(EncodableValue("\\\\.\\DISPLAY2"), EncodableValue(10), EncodableValue(20),
                   EncodableValue(int64_t{300}), EncodableValue(200));
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  const auto* region = std::get_if<RegionTarget>(&control_->last_options.source);
  ASSERT_NE(region, nullptr);
  EXPECT_EQ(region->monitor_id, L"\\\\.\\DISPLAY2");
  EXPECT_EQ(region->rect.x, 10u);
  EXPECT_EQ(region->rect.y, 20u);
  EXPECT_EQ(region->rect.width, 300u);
  EXPECT_EQ(region->rect.height, 200u);
  ASSERT_TRUE(Call("stopRecording").success);

  args[EncodableValue("source")] = RegionSource(EncodableValue(), EncodableValue(0),
                                                EncodableValue(0), EncodableValue(2),
                                                EncodableValue(2));
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_EQ(std::get<RegionTarget>(control_->last_options.source).monitor_id, L"")
      << "A null monitor id means the primary monitor";
}

TEST_F(PluginTest, MalformedRegionIsInvalidRegion) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  const EncodableValue bad[] = {EncodableValue(-1), EncodableValue(), EncodableValue("10"),
                                EncodableValue(int64_t{1} << 40)};
  for (const EncodableValue& value : bad) {
    args[EncodableValue("source")] = RegionSource(EncodableValue(), EncodableValue(0), value,
                                                  EncodableValue(10), EncodableValue(10));
    EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "invalidRegion");
  }
  args[EncodableValue("source")] = RegionSource(EncodableValue(""), EncodableValue(0),
                                                EncodableValue(0), EncodableValue(10),
                                                EncodableValue(10));
  EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "monitorNotFound");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(PluginTest, MalformedSourceIsRejected) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] = EncodableValue("monitor");
  EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "captureUnavailable");
  args[EncodableValue("source")] = EncodableValue(EncodableMap{});
  EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "captureUnavailable");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(PluginTest, MonitorNotFoundFromFactoryReachesDart) {
  control_->create_error =
      RecorderError{ErrorCode::kMonitorNotFound, "unplugged", std::nullopt};
  EXPECT_EQ(Call("startRecording", StartArgs("a.mp4", 30)).error_code, "monitorNotFound");
  EXPECT_EQ(std::get<std::string>(Call("getState").value), "error");
}

TEST_F(PluginTest, GetWindowsReturnsWindowMaps) {
  const Reply reply = Call("getWindows");
  ASSERT_TRUE(reply.success);
  const auto& list = std::get<flutter::EncodableList>(reply.value);
  ASSERT_EQ(list.size(), 2u);

  const auto& notepad = std::get<EncodableMap>(list[0]);
  EXPECT_EQ(std::get<int64_t>(notepad.at(EncodableValue("id"))), 0x10010);
  EXPECT_EQ(std::get<std::string>(notepad.at(EncodableValue("title"))), "Untitled - Notepad");
  EXPECT_EQ(std::get<std::string>(notepad.at(EncodableValue("processName"))), "notepad.exe");
  EXPECT_EQ(std::get<int32_t>(notepad.at(EncodableValue("x"))), -8);
  EXPECT_EQ(std::get<int32_t>(notepad.at(EncodableValue("width"))), 1200);
  EXPECT_FALSE(std::get<bool>(notepad.at(EncodableValue("isMinimized"))));

  const auto& minimized = std::get<EncodableMap>(list[1]);
  EXPECT_EQ(std::get<std::string>(minimized.at(EncodableValue("title"))),
            "\xD0\x97\xD0\xB0\xD0\xBC\xD0\xB5\xD1\x82\xD0\xBA\xD0\xB8")  // UTF-8.
      << "Titles are sent as UTF-8";
  EXPECT_TRUE(std::get<bool>(minimized.at(EncodableValue("isMinimized"))));
}

TEST_F(PluginTest, StartRecordingPassesWindowToFactory) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("source")] = EncodableValue(EncodableMap{
      {EncodableValue("type"), EncodableValue("window")},
      {EncodableValue("windowId"), EncodableValue(int64_t{0x10010})},
  });
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  const auto* window = std::get_if<WindowTarget>(&control_->last_options.source);
  ASSERT_NE(window, nullptr);
  EXPECT_EQ(window->window, reinterpret_cast<HWND>(static_cast<intptr_t>(0x10010)));
}

TEST_F(PluginTest, InvalidWindowIdIsWindowNotFound) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  for (const EncodableValue& id : {EncodableValue(0), EncodableValue("1"), EncodableValue()}) {
    args[EncodableValue("source")] = EncodableValue(EncodableMap{
        {EncodableValue("type"), EncodableValue("window")},
        {EncodableValue("windowId"), id},
    });
    EXPECT_EQ(Call("startRecording", EncodableValue(args)).error_code, "windowNotFound");
  }
  EXPECT_EQ(control_->created, 0);
}

TEST_F(PluginTest, SendsAResultEventForEveryFinishedRecording) {
  auto sink = std::make_unique<RecordingSink>();
  RecordingSink* events = sink.get();
  plugin_.SetEventSink(std::move(sink));

  ASSERT_TRUE(Call("startRecording", StartArgs("C:\\v\\a.mp4", 30)).success);
  ASSERT_TRUE(Call("stopRecording").success);
  ASSERT_TRUE(Call("startRecording", StartArgs("C:\\v\\b.mp4", 30)).success);
  control_->CloseSourceAsync();
  ASSERT_TRUE(WaitUntil([&] { return events->ResultCount() == 2; }));
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording")
      << "The recording already finished on its own";

  const std::vector<EncodableValue> all = events->events();
  std::vector<std::string> states;
  std::vector<EncodableMap> results;
  for (const EncodableValue& event : all) {
    if (const auto* state = std::get_if<std::string>(&event)) states.push_back(*state);
    if (const auto* result = std::get_if<EncodableMap>(&event)) results.push_back(*result);
  }
  EXPECT_EQ(states, (std::vector<std::string>{"starting", "recording", "stopping", "idle",
                                              "starting", "recording", "stopping", "idle"}));
  ASSERT_EQ(results.size(), 2u);
  EXPECT_EQ(std::get<std::string>(results[0].at(EncodableValue("path"))), "C:\\v\\a.mp4");
  EXPECT_EQ(std::get<std::string>(results[0].at(EncodableValue("endReason"))), "stopRequested");
  EXPECT_EQ(std::get<std::string>(results[1].at(EncodableValue("path"))), "C:\\v\\b.mp4");
  EXPECT_EQ(std::get<std::string>(results[1].at(EncodableValue("endReason"))), "sourceClosed");
  EXPECT_EQ(std::get<int64_t>(results[1].at(EncodableValue("durationMicros"))), 2'000'000);
  EXPECT_EQ(events->error_count(), 0);
}

TEST_F(PluginTest, StartRecordingPassesSystemAudio) {
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("audio")] = EncodableValue(EncodableMap{
      {EncodableValue("systemAudio"), EncodableValue(true)},
      {EncodableValue("microphone"), EncodableValue()},
      {EncodableValue("separateAudioPath"), EncodableValue()},
  });
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  ASSERT_TRUE(control_->last_options.audio.has_value());
  EXPECT_TRUE(control_->last_options.audio->system_audio);
  ASSERT_TRUE(Call("stopRecording").success);

  args[EncodableValue("audio")] = EncodableValue();
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  EXPECT_FALSE(control_->last_options.audio.has_value()) << "Null audio is silent";
}

TEST_F(PluginTest, GetAudioDevicesReturnsDeviceMaps) {
  const Reply reply = Call("getAudioDevices");
  ASSERT_TRUE(reply.success);
  const auto& list = std::get<flutter::EncodableList>(reply.value);
  ASSERT_EQ(list.size(), 2u);
  const auto& first = std::get<EncodableMap>(list[0]);
  EXPECT_EQ(std::get<std::string>(first.at(EncodableValue("id"))), "{0.0.1.00000000}.{mic-1}");
  EXPECT_EQ(std::get<std::string>(first.at(EncodableValue("name"))), "Microphone (USB Audio)");
  EXPECT_TRUE(std::get<bool>(first.at(EncodableValue("isDefault"))));
  const auto& second = std::get<EncodableMap>(list[1]);
  EXPECT_EQ(std::get<std::string>(second.at(EncodableValue("name"))), "Headset \xC3\xA9");
  EXPECT_FALSE(std::get<bool>(second.at(EncodableValue("isDefault"))));

  audio_devices_->devices.clear();
  EXPECT_TRUE(std::get<flutter::EncodableList>(Call("getAudioDevices").value).empty());
}

TEST_F(PluginTest, StartRecordingPassesTheMicrophone) {
  auto start_with = [this](EncodableMap audio) {
    auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
    args[EncodableValue("audio")] = EncodableValue(std::move(audio));
    const bool ok = Call("startRecording", EncodableValue(args)).success;
    const RecordingOptions options = control_->last_options;
    EXPECT_TRUE(Call("stopRecording").success);
    EXPECT_TRUE(ok);
    return options.audio.value_or(AudioCaptureOptions{});
  };
  const AudioCaptureOptions chosen = start_with(
      {{EncodableValue("systemAudio"), EncodableValue(true)},
       {EncodableValue("microphone"),
        EncodableValue(EncodableMap{{EncodableValue("deviceId"), EncodableValue("{mic-\xC3\xA9}")}})}});
  EXPECT_TRUE(chosen.system_audio);
  ASSERT_TRUE(chosen.microphone.has_value());
  EXPECT_EQ(chosen.microphone->device_id, L"{mic-\x00e9}");

  const AudioCaptureOptions only_default = start_with(
      {{EncodableValue("systemAudio"), EncodableValue(false)},
       {EncodableValue("microphone"),
        EncodableValue(EncodableMap{{EncodableValue("deviceId"), EncodableValue()}})}});
  EXPECT_FALSE(only_default.system_audio);
  ASSERT_TRUE(only_default.microphone.has_value());
  EXPECT_TRUE(only_default.microphone->device_id.empty());
}

TEST_F(PluginTest, SeparateAudioPathIsPassedAndReturned) {
  const std::string audio_path = WideToUtf8(L"C:\\\u0417\u0432\u0443\u043a\\a.wav");
  auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
  args[EncodableValue("audio")] = EncodableValue(EncodableMap{
      {EncodableValue("systemAudio"), EncodableValue(true)},
      {EncodableValue("separateAudioPath"), EncodableValue(audio_path)}});
  ASSERT_TRUE(Call("startRecording", EncodableValue(args)).success);
  ASSERT_TRUE(control_->last_options.audio.has_value());
  EXPECT_EQ(control_->last_options.audio->separate_audio_path, Utf8ToWide(audio_path));

  const Reply stop = Call("stopRecording");
  ASSERT_TRUE(stop.success) << stop.error_code;
  const auto& map = std::get<EncodableMap>(stop.value);
  EXPECT_EQ(std::get<std::string>(map.at(EncodableValue("audioPath"))), audio_path);
}

TEST_F(PluginTest, InvalidAudioOptionsAreRejected) {
  auto start_with = [this](EncodableMap audio) {
    auto args = std::get<EncodableMap>(StartArgs("a.mp4", 30));
    args[EncodableValue("audio")] = EncodableValue(std::move(audio));
    return Call("startRecording", EncodableValue(args)).error_code;
  };
  EXPECT_EQ(start_with({{EncodableValue("microphone"),
                         EncodableValue(EncodableMap{{EncodableValue("deviceId"), EncodableValue("")}})}}),
            "audioDeviceNotFound");
  EXPECT_EQ(start_with({{EncodableValue("microphone"), EncodableValue("mic")}}),
            "audioDeviceNotFound");
  EXPECT_EQ(start_with({{EncodableValue("systemAudio"), EncodableValue(true)},
                        {EncodableValue("separateAudioPath"), EncodableValue("")}}),
            "invalidOutputPath");
  EXPECT_EQ(start_with({{EncodableValue("systemAudio"), EncodableValue(true)},
                        {EncodableValue("separateAudioPath"), EncodableValue(5)}}),
            "invalidOutputPath");
  EXPECT_EQ(start_with({{EncodableValue("systemAudio"), EncodableValue(false)}}),
            "audioUnavailable");
  EXPECT_EQ(control_->created.load(), 0);
}

EncodableValue ScreenshotArgs(EncodableValue destination) {
  return EncodableValue(EncodableMap{
      {EncodableValue("source"), EncodableValue(EncodableMap{
                                     {EncodableValue("type"), EncodableValue("window")},
                                     {EncodableValue("windowId"), EncodableValue(int64_t{77})},
                                 })},
      {EncodableValue("destination"), std::move(destination)},
      {EncodableValue("format"), EncodableValue("webp")},
      {EncodableValue("quality"), EncodableValue(55)},
      {EncodableValue("showCursor"), EncodableValue(false)},
      {EncodableValue("resolution"), EncodableValue("p1080")},
  });
}

EncodableValue FileDestinationArg(const std::string& path) {
  return EncodableValue(EncodableMap{
      {EncodableValue("type"), EncodableValue("file")},
      {EncodableValue("path"), EncodableValue(path)},
  });
}

EncodableValue ClipboardDestinationArg() {
  return EncodableValue(EncodableMap{{EncodableValue("type"), EncodableValue("clipboard")}});
}

TEST_F(PluginTest, TakeScreenshotPassesTheRequestAndReturnsTheResult) {
  screenshots_->result = {L"C:\\s\\\x00e9.webp", 800, 600};
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(FileDestinationArg("C:\\s\\\xC3\xA9.webp")));
  ASSERT_TRUE(reply.success) << reply.error_code;
  const auto& map = std::get<EncodableMap>(reply.value);
  EXPECT_EQ(std::get<std::string>(map.at(EncodableValue("path"))), "C:\\s\\\xC3\xA9.webp");
  EXPECT_EQ(std::get<int32_t>(map.at(EncodableValue("width"))), 800);
  EXPECT_EQ(std::get<int32_t>(map.at(EncodableValue("height"))), 600);

  const auto requests = screenshots_->requests();
  ASSERT_EQ(requests.size(), 1u);
  const ScreenshotRequest& request = requests.front();
  ASSERT_TRUE(std::holds_alternative<WindowTarget>(request.source));
  EXPECT_EQ(WindowId(std::get<WindowTarget>(request.source).window), 77);
  ASSERT_TRUE(std::holds_alternative<FileDestination>(request.destination));
  EXPECT_EQ(std::get<FileDestination>(request.destination).path, L"C:\\s\\\x00e9.webp");
  EXPECT_EQ(request.format, ImageFormat::kWebp);
  EXPECT_EQ(request.quality, 55u);
  EXPECT_FALSE(request.show_cursor);
  EXPECT_EQ(request.resolution, VideoResolution::kP1080);
}

TEST_F(PluginTest, TakeScreenshotToTheClipboardReturnsNoPath) {
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(ClipboardDestinationArg()));
  ASSERT_TRUE(reply.success) << reply.error_code;
  EXPECT_TRUE(std::get<EncodableMap>(reply.value).at(EncodableValue("path")).IsNull());
  EXPECT_TRUE(std::holds_alternative<ClipboardDestination>(
      screenshots_->requests().front().destination));
}

TEST_F(PluginTest, TakeScreenshotDefaults) {
  const Reply reply = Call("takeScreenshot", EncodableValue(EncodableMap{
                                                 {EncodableValue("destination"),
                                                  ClipboardDestinationArg()},
                                             }));
  ASSERT_TRUE(reply.success) << reply.error_code;
  const ScreenshotRequest request = screenshots_->requests().front();
  EXPECT_TRUE(std::holds_alternative<MonitorTarget>(request.source));
  EXPECT_EQ(request.format, ImageFormat::kPng);
  EXPECT_EQ(request.quality, 90u);
  EXPECT_TRUE(request.show_cursor);
  EXPECT_EQ(request.resolution, VideoResolution::kOriginal);
}

TEST_F(PluginTest, TakeScreenshotRejectsInvalidArguments) {
  auto with = [](const char* key, EncodableValue value) {
    auto args = std::get<EncodableMap>(ScreenshotArgs(ClipboardDestinationArg()));
    args[EncodableValue(key)] = std::move(value);
    return EncodableValue(args);
  };
  EXPECT_EQ(Call("takeScreenshot", with("format", EncodableValue("gif"))).error_code,
            "invalidImageFormat");
  EXPECT_EQ(Call("takeScreenshot", with("quality", EncodableValue(0))).error_code,
            "invalidImageFormat");
  EXPECT_EQ(Call("takeScreenshot", with("quality", EncodableValue(101))).error_code,
            "invalidImageFormat");
  EXPECT_EQ(Call("takeScreenshot", with("destination", FileDestinationArg(""))).error_code,
            "invalidOutputPath");
  EXPECT_EQ(Call("takeScreenshot", with("destination", EncodableValue())).error_code,
            "invalidOutputPath");
  EXPECT_EQ(Call("takeScreenshot", with("source", MonitorSource(EncodableValue("")))).error_code,
            "monitorNotFound");
  EXPECT_EQ(Call("takeScreenshot").error_code, "invalidOutputPath");
  EXPECT_TRUE(screenshots_->requests().empty());
}

TEST_F(PluginTest, TakeScreenshotErrorsReachDart) {
  screenshots_->error = RecorderError{ErrorCode::kFileAccessDenied, "denied", E_ACCESSDENIED};
  EXPECT_EQ(Call("takeScreenshot", ScreenshotArgs(FileDestinationArg("a.webp"))).error_code,
            "fileAccessDenied");
}

TEST_F(PluginTest, TakeScreenshotWhileRecordingIsAlreadyRecording) {
  ASSERT_TRUE(Call("startRecording", StartArgs("a.mp4", 30)).success);
  EXPECT_EQ(Call("takeScreenshot", ScreenshotArgs(ClipboardDestinationArg())).error_code,
            "alreadyRecording");
  EXPECT_TRUE(screenshots_->requests().empty());
  ASSERT_TRUE(Call("stopRecording").success);
  EXPECT_TRUE(Call("takeScreenshot", ScreenshotArgs(ClipboardDestinationArg())).success);
}

TEST_F(PluginTest, UnknownMethodIsNotImplemented) {
  EXPECT_TRUE(Call("getPlatformVersion").not_implemented);
}

}  // namespace test
}  // namespace desktop_screen_recorder
