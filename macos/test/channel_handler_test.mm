#include "src/channel_handler.h"

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <gtest/gtest.h>

#include <cerrno>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#import "desktop_screen_recorder_core/DSRChannel.h"
#include "src/channel_codec.h"
#include "src/main_queue_dispatcher.h"
#include "test/fake_providers.h"
#include "test/fake_recording_session.h"
#include "test/fake_screen_capture_access.h"
#include "test/fake_screenshot.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

// |map| with |key| set to |value| (nil means NSNull, as Flutter sends null).
NSDictionary* With(NSDictionary* map, NSString* key, id value) {
  NSMutableDictionary* copy = [map mutableCopy];
  copy[key] = value ?: [NSNull null];
  return copy;
}

std::string Str(id value) {
  return [value isKindOfClass:[NSString class]] ? std::string([value UTF8String])
                                                : "<not a string>";
}

bool IsBoolean(id value) {
  return [value isKindOfClass:[NSNumber class]] &&
         CFGetTypeID((__bridge CFTypeRef)value) == CFBooleanGetTypeID();
}

// Dart gets a bool only from a CFBoolean.
bool Bool(id value) {
  EXPECT_TRUE(IsBoolean(value)) << "Not a bool";
  return IsBoolean(value) && [value boolValue];
}

int64_t Int(id value) {
  const bool ok = [value isKindOfClass:[NSNumber class]] && !IsBoolean(value) &&
                  !CFNumberIsFloatType((__bridge CFNumberRef)value);
  EXPECT_TRUE(ok) << "Not an integer";
  return ok ? [value longLongValue] : -999;
}

bool IsNull(id value) { return value == [NSNull null]; }

id At(id map, NSString* key) {
  id value = [map isKindOfClass:[NSDictionary class]] ? map[key] : nil;
  EXPECT_NE(value, nil) << "No key " << key.UTF8String;
  return value;
}

struct Reply {
  bool success = false;
  bool not_implemented = false;
  id value = nil;
  std::string error_code;
  id details = nil;
};

struct Events {
  NSMutableArray* values = [NSMutableArray array];
  std::vector<RecorderError> errors;
  bool wrong_thread = false;
};

// Collects events; all of them must arrive on the main (test) thread.
class CollectingSink final : public IEventSink {
 public:
  explicit CollectingSink(std::shared_ptr<Events> events) : events_(std::move(events)) {}
  void Send(id event) override {
    events_->wrong_thread |= ![NSThread isMainThread];
    [events_->values addObject:event];
  }
  void SendError(const RecorderError& error) override {
    events_->wrong_thread |= ![NSThread isMainThread];
    events_->errors.push_back(error);
  }

 private:
  std::shared_ptr<Events> events_;
};

// Runs the main queue until |condition| holds, for up to 5 seconds.
bool RunUntil(const std::function<bool()>& condition) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!condition()) {
    if (std::chrono::steady_clock::now() > deadline) return false;
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
  }
  return true;
}

class ChannelHandlerTest : public ::testing::Test {
 protected:
  ChannelHandlerTest()
      : handler_(std::make_unique<ChannelHandler>(
            std::make_unique<MainQueueDispatcher>(), std::make_unique<CollectingSink>(events_),
            Backend{capabilities_, monitors_, windows_, audio_devices_, screenshots_,
                    FakeFactory(control_), access_, [this] { ++cancelled_; }})) {}

  void SetUp() override { ASSERT_TRUE([NSThread isMainThread]); }

  ~ChannelHandlerTest() override {
    handler_.reset();
    EXPECT_FALSE(events_->wrong_thread);
  }

  Reply Call(const char* method, id arguments = nil) {
    std::optional<Reply> reply;
    int replies = 0;
    handler_->HandleMethodCall(method, arguments, [&](id result) {
      ++replies;
      EXPECT_TRUE([NSThread isMainThread]) << "Replies belong on the main thread";
      reply.emplace();
      if (result == DSRMethodNotImplemented) {
        reply->not_implemented = true;
      } else if ([result isKindOfClass:[DSRChannelError class]]) {
        DSRChannelError* error = result;
        reply->error_code = error.code.UTF8String;
        reply->details = error.details;
      } else {
        reply->success = true;
        reply->value = result;
      }
    });
    EXPECT_TRUE(RunUntil([&] { return reply.has_value(); })) << method << " got no reply";
    EXPECT_EQ(replies, 1);
    return reply.value_or(Reply{});
  }

  std::string State() { return Str(Call("getState").value); }

  static NSDictionary* StartArgs(NSString* path = @"/v/a.mp4", int fps = 30) {
    return @{@"outputPath" : path, @"fps" : @(fps)};
  }
  static NSDictionary* Monitor(id monitor_id) {
    return @{@"type" : @"monitor", @"monitorId" : monitor_id ?: [NSNull null]};
  }
  static NSDictionary* Window(id window_id) {
    return @{@"type" : @"window", @"windowId" : window_id ?: [NSNull null]};
  }
  static NSDictionary* Region(id monitor, id x, id y, id width, id height) {
    return @{
      @"type" : @"region",
      @"monitorId" : monitor ?: [NSNull null],
      @"x" : x ?: [NSNull null],
      @"y" : y ?: [NSNull null],
      @"width" : width ?: [NSNull null],
      @"height" : height ?: [NSNull null],
    };
  }

  // Starts and stops a recording; returns the options the factory got.
  RecordingOptions Record(id arguments) {
    const Reply start = Call("startRecording", arguments);
    EXPECT_TRUE(start.success) << start.error_code;
    const RecordingOptions options = control_->last_options;
    EXPECT_TRUE(Call("stopRecording").success);
    return options;
  }

  std::string StartError(id arguments) { return Call("startRecording", arguments).error_code; }

  std::shared_ptr<Events> events_ = std::make_shared<Events>();
  std::shared_ptr<FakeSessionControl> control_ = std::make_shared<FakeSessionControl>();
  Capabilities capabilities_{.windows = true, .system_picker = true};
  int cancelled_ = 0;
  std::shared_ptr<FakeMonitorProvider> monitors_ = std::make_shared<FakeMonitorProvider>();
  std::shared_ptr<FakeWindowProvider> windows_ = std::make_shared<FakeWindowProvider>();
  std::shared_ptr<FakeAudioDeviceProvider> audio_devices_ =
      std::make_shared<FakeAudioDeviceProvider>();
  std::shared_ptr<FakeScreenshotTaker> screenshots_ = std::make_shared<FakeScreenshotTaker>();
  std::shared_ptr<FakeScreenCaptureAccess> access_ = std::make_shared<FakeScreenCaptureAccess>();
  std::unique_ptr<ChannelHandler> handler_;
};

NSDictionary* FileArg(NSString* path) { return @{@"type" : @"file", @"path" : path}; }
NSDictionary* ClipboardArg() { return @{@"type" : @"clipboard"}; }

NSDictionary* ScreenshotArgs(id destination) {
  return @{
    @"source" : @{@"type" : @"window", @"windowId" : @77},
    @"destination" : destination ?: [NSNull null],
    @"format" : @"webp",
    @"quality" : @55,
    @"showCursor" : @NO,
    @"resolution" : @"p1080",
  };
}

}  // namespace

TEST_F(ChannelHandlerTest, StartGetStateStop) {
  EXPECT_EQ(State(), "idle");
  const Reply start = Call("startRecording", StartArgs(@"/Видео/a.mp4"));
  EXPECT_TRUE(start.success);
  EXPECT_EQ(start.value, nil);
  EXPECT_EQ(State(), "recording");

  const Reply stop = Call("stopRecording");
  ASSERT_TRUE(stop.success) << stop.error_code;
  EXPECT_EQ(Str(At(stop.value, @"path")), "/Видео/a.mp4");
  EXPECT_EQ(Int(At(stop.value, @"durationMicros")), 2'000'000);
  EXPECT_EQ(Int(At(stop.value, @"width")), 1920);
  EXPECT_EQ(Int(At(stop.value, @"height")), 1080);
  EXPECT_EQ(Str(At(stop.value, @"endReason")), "stopRequested");
  EXPECT_TRUE(IsNull(At(stop.value, @"audioPath")));
  EXPECT_EQ(State(), "idle");
}

TEST_F(ChannelHandlerTest, ResultTellsWhichEncoderWasUsed) {
  control_->summary.encoder = {true, "Apple H.264 (HW)"};
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  id encoder = At(Call("stopRecording").value, @"encoder");
  EXPECT_TRUE(Bool(At(encoder, @"hardware")));
  EXPECT_EQ(Str(At(encoder, @"name")), "Apple H.264 (HW)");

  control_->summary.encoder = {false, ""};
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  encoder = At(Call("stopRecording").value, @"encoder");
  EXPECT_FALSE(Bool(At(encoder, @"hardware")));
  EXPECT_TRUE(IsNull(At(encoder, @"name"))) << "An encoder without a name sends null";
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
  EXPECT_EQ(StartError(nil), "invalidOutputPath");
  EXPECT_EQ(StartError(StartArgs(@"a.mp4", 25)), "invalidFps");
  EXPECT_EQ(StartError(@{@"outputPath" : @"a.mp4"}), "invalidFps");
  EXPECT_EQ(StartError(@{@"outputPath" : @5, @"fps" : @30}), "invalidOutputPath");
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording");

  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  EXPECT_EQ(StartError(StartArgs()), "alreadyRecording");

  control_->stop_error = RecorderError{ErrorCode::kFinalizationFailed, "disk full", -12'915};
  const Reply stop = Call("stopRecording");
  EXPECT_EQ(stop.error_code, "finalizationFailed");
  EXPECT_EQ(Int(At(stop.details, @"status")), -12'915);
  EXPECT_EQ(State(), "error");
}

TEST_F(ChannelHandlerTest, ErrorFromTheFactoryReachesDart) {
  control_->create_error = RecorderError{ErrorCode::kMonitorNotFound, "unplugged", std::nullopt};
  const Reply reply = Call("startRecording", StartArgs());
  EXPECT_EQ(reply.error_code, "monitorNotFound");
  EXPECT_EQ(reply.details, nil);
  EXPECT_EQ(State(), "error");
}

TEST_F(ChannelHandlerTest, GetCapabilitiesReturnsAMapOfFlags) {
  const Reply reply = Call("getCapabilities");
  ASSERT_TRUE(reply.success);
  for (NSString* key : @[ @"windows", @"systemPicker" ]) {
    EXPECT_TRUE(Bool(At(reply.value, key))) << key.UTF8String;
  }
  for (NSString* key : @[ @"monitors", @"regions", @"audio", @"screenshots", @"hardwareEncoder" ]) {
    EXPECT_FALSE(Bool(At(reply.value, key))) << key.UTF8String;
  }
}

TEST_F(ChannelHandlerTest, GetMonitorsReturnsMonitorMaps) {
  const Reply reply = Call("getMonitors");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ([reply.value count], 2u);
  id primary = reply.value[0];
  EXPECT_EQ(Str(At(primary, @"id")), "DP-1");
  EXPECT_EQ(Str(At(primary, @"name")), "Primary Display");
  EXPECT_EQ(Int(At(primary, @"width")), 3840);
  EXPECT_EQ(Int(At(primary, @"height")), 2160);
  EXPECT_TRUE(Bool(At(primary, @"isPrimary")));
  id second = reply.value[1];
  EXPECT_EQ(Int(At(second, @"x")), -1920);
  EXPECT_EQ(Int(At(second, @"y")), 120);
  EXPECT_EQ(Str(At(second, @"name")), "");
  EXPECT_FALSE(Bool(At(second, @"isPrimary")));

  monitors_->items.clear();
  const Reply empty = Call("getMonitors");
  ASSERT_TRUE(empty.success);
  EXPECT_EQ([empty.value count], 0u);
}

TEST_F(ChannelHandlerTest, GetWindowsReturnsWindowMaps) {
  const Reply reply = Call("getWindows");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ([reply.value count], 2u);
  id first = reply.value[0];
  EXPECT_EQ(Int(At(first, @"id")), 0x2000007);
  EXPECT_EQ(Str(At(first, @"title")), "Заметки");
  EXPECT_EQ(Str(At(first, @"processName")), "TextEdit");
  EXPECT_EQ(Int(At(first, @"x")), -8);
  EXPECT_EQ(Int(At(first, @"y")), 100);
  EXPECT_EQ(Int(At(first, @"width")), 1200);
  EXPECT_EQ(Int(At(first, @"height")), 800);
  EXPECT_FALSE(Bool(At(first, @"isMinimized")));
  EXPECT_TRUE(Bool(At(reply.value[1], @"isMinimized")));
}

TEST_F(ChannelHandlerTest, GetAudioDevicesReturnsDeviceMaps) {
  const Reply reply = Call("getAudioDevices");
  ASSERT_TRUE(reply.success);
  ASSERT_EQ([reply.value count], 2u);
  id first = reply.value[0];
  EXPECT_EQ(Str(At(first, @"id")), "usb-mic");
  EXPECT_EQ(Str(At(first, @"name")), "Microphone (USB Audio)");
  EXPECT_TRUE(Bool(At(first, @"isDefault")));
  EXPECT_EQ(Str(At(reply.value[1], @"name")), "Headset é");
  EXPECT_FALSE(Bool(At(reply.value[1], @"isDefault")));
}

TEST_F(ChannelHandlerTest, ProviderErrorsReachDart) {
  const RecorderError error{ErrorCode::kUnsupportedPlatform, "later", std::nullopt};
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
  EXPECT_EQ(monitor_id(Record(With(StartArgs(), @"source", Monitor(@"HDMI-1")))), "HDMI-1");
  // A null id, a null source and an absent source mean the primary monitor.
  EXPECT_EQ(monitor_id(Record(With(StartArgs(), @"source", Monitor(nil)))), "");
  EXPECT_EQ(monitor_id(Record(With(StartArgs(), @"source", nil))), "");
  EXPECT_EQ(monitor_id(Record(StartArgs())), "");
}

TEST_F(ChannelHandlerTest, PassesTheWindow) {
  const RecordingOptions options = Record(With(StartArgs(), @"source", Window(@0x2000007)));
  const auto* window = std::get_if<WindowTarget>(&options.source);
  ASSERT_NE(window, nullptr);
  EXPECT_EQ(window->window, 0x2000007u);

  // The largest CGWindowID.
  EXPECT_EQ(std::get<WindowTarget>(
                Record(With(StartArgs(), @"source", Window(@(int64_t{UINT32_MAX})))).source)
                .window,
            UINT32_MAX);
}

TEST_F(ChannelHandlerTest, PassesTheRegion) {
  RecordingOptions options =
      Record(With(StartArgs(), @"source", Region(@"HDMI-1", @10, @20, @300, @200)));
  const auto* region = std::get_if<RegionTarget>(&options.source);
  ASSERT_NE(region, nullptr);
  EXPECT_EQ(region->monitor_id, "HDMI-1");
  EXPECT_EQ(region->rect.x, 10u);
  EXPECT_EQ(region->rect.y, 20u);
  EXPECT_EQ(region->rect.width, 300u);
  EXPECT_EQ(region->rect.height, 200u);

  options = Record(With(StartArgs(), @"source", Region(nil, @0, @0, @2, @2)));
  EXPECT_EQ(std::get<RegionTarget>(options.source).monitor_id, "");
}

TEST_F(ChannelHandlerTest, PassesTheSystemPicker) {
  for (const bool reuse : {false, true}) {
    const RecordingOptions options = Record(@{
      @"outputPath" : @"/v/a.mp4",
      @"fps" : @30,
      @"source" : @{@"type" : @"systemPicker", @"reuseSelection" : @(reuse)},
    });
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
  const auto error = [this](id source) { return StartError(With(StartArgs(), @"source", source)); };
  EXPECT_EQ(error(Monitor(@42)), "monitorNotFound");
  EXPECT_EQ(error(Monitor(@"")), "monitorNotFound");
  // Bools and doubles are not ids; a CGWindowID is 32 bits wide.
  for (id window_id : @[ @0, @"1", [NSNull null], @YES, @1.5, @(-1), @(int64_t{1} << 32) ]) {
    EXPECT_EQ(error(Window(window_id)), "windowNotFound") << [window_id description].UTF8String;
  }
  for (id bad : @[ @(-1), [NSNull null], @"10", @(int64_t{1} << 40), @NO, @2.0 ]) {
    EXPECT_EQ(error(Region(nil, @0, bad, @10, @10)), "invalidRegion")
        << [bad description].UTF8String;
  }
  EXPECT_EQ(error(Region(@"", @0, @0, @10, @10)), "monitorNotFound");
  EXPECT_EQ(error(@"monitor"), "captureUnavailable");
  EXPECT_EQ(error(@{}), "captureUnavailable");
  EXPECT_EQ(error(@{@"type" : @"hologram"}), "captureUnavailable");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(ChannelHandlerTest, PassesCursorBorderAndEncoderFlags) {
  RecordingOptions options = Record(StartArgs());
  EXPECT_TRUE(options.show_cursor) << "Absent means shown";
  EXPECT_TRUE(options.show_border) << "Absent means shown";
  EXPECT_FALSE(options.hardware_encoder) << "Absent means software";

  NSDictionary* args = With(StartArgs(), @"showCursor", @NO);
  args = With(args, @"showBorder", @NO);
  options = Record(With(args, @"hardwareEncoder", @YES));
  EXPECT_FALSE(options.show_cursor);
  EXPECT_FALSE(options.show_border);
  EXPECT_TRUE(options.hardware_encoder);

  // An integer is not a bool: the default stays.
  options = Record(With(StartArgs(), @"hardwareEncoder", @1));
  EXPECT_FALSE(options.hardware_encoder);
}

TEST_F(ChannelHandlerTest, PassesQualityAndResolution) {
  const std::pair<NSString*, VideoQuality> qualities[] = {
      {@"low", VideoQuality::kLow},
      {@"medium", VideoQuality::kMedium},
      {@"high", VideoQuality::kHigh},
      {@"ultra", VideoQuality::kMedium},  // Unknown names fall back to medium.
  };
  for (const auto& [name, quality] : qualities) {
    EXPECT_EQ(Record(With(StartArgs(), @"quality", name)).quality, quality) << name.UTF8String;
  }
  const std::pair<NSString*, VideoResolution> resolutions[] = {
      {@"original", VideoResolution::kOriginal}, {@"p720", VideoResolution::kP720},
      {@"p1080", VideoResolution::kP1080},       {@"p1440", VideoResolution::kP1440},
      {@"p2160", VideoResolution::kP2160},
      {@"p4320", VideoResolution::kOriginal},  // Unknown names keep the size.
  };
  for (const auto& [name, resolution] : resolutions) {
    EXPECT_EQ(Record(With(StartArgs(), @"resolution", name)).resolution, resolution)
        << name.UTF8String;
  }
  const RecordingOptions defaults = Record(StartArgs());
  EXPECT_EQ(defaults.quality, VideoQuality::kMedium);
  EXPECT_EQ(defaults.resolution, VideoResolution::kOriginal);
}

TEST_F(ChannelHandlerTest, PassesAudioOptions) {
  EXPECT_FALSE(Record(With(StartArgs(), @"audio", nil)).audio.has_value());

  auto audio = Record(With(StartArgs(), @"audio", @{
                 @"systemAudio" : @YES,
                 @"microphone" : [NSNull null],
                 @"separateAudioPath" : [NSNull null],
               })).audio;
  ASSERT_TRUE(audio.has_value());
  EXPECT_TRUE(audio->system_audio);
  EXPECT_FALSE(audio->microphone.has_value());
  EXPECT_EQ(audio->separate_audio_path, "");

  audio = Record(With(StartArgs(), @"audio", @{
            @"systemAudio" : @YES,
            @"microphone" : @{@"deviceId" : @"mic-é"},
          })).audio;
  ASSERT_TRUE(audio && audio->microphone);
  EXPECT_TRUE(audio->system_audio);
  EXPECT_EQ(audio->microphone->device_id, "mic-é");

  audio = Record(With(StartArgs(), @"audio", @{
            @"systemAudio" : @NO,
            @"microphone" : @{@"deviceId" : [NSNull null]},
          })).audio;
  ASSERT_TRUE(audio && audio->microphone);
  EXPECT_FALSE(audio->system_audio);
  EXPECT_EQ(audio->microphone->device_id, "") << "Null means the default microphone";
}

TEST_F(ChannelHandlerTest, SeparateAudioPathIsPassedAndReturned) {
  ASSERT_TRUE(Call("startRecording", With(StartArgs(), @"audio", @{
                     @"systemAudio" : @YES,
                     @"separateAudioPath" : @"/Звук/a.wav",
                   }))
                  .success);
  EXPECT_EQ(control_->last_options.audio->separate_audio_path, "/Звук/a.wav");
  EXPECT_EQ(Str(At(Call("stopRecording").value, @"audioPath")), "/Звук/a.wav");
}

TEST_F(ChannelHandlerTest, InvalidAudioOptionsAreRejected) {
  const auto error = [this](id audio) { return StartError(With(StartArgs(), @"audio", audio)); };
  EXPECT_EQ(error(@{@"microphone" : @{@"deviceId" : @""}}), "audioDeviceNotFound");
  EXPECT_EQ(error(@{@"microphone" : @"mic"}), "audioDeviceNotFound");
  EXPECT_EQ(error(@{@"systemAudio" : @YES, @"separateAudioPath" : @""}), "invalidOutputPath");
  EXPECT_EQ(error(@{@"systemAudio" : @YES, @"separateAudioPath" : @5}), "invalidOutputPath");
  EXPECT_EQ(error(@{@"systemAudio" : @NO}), "audioUnavailable");
  EXPECT_EQ(error(@"loud"), "audioUnavailable");
  EXPECT_EQ(control_->created, 0);
}

TEST_F(ChannelHandlerTest, SendsStatesAndAResultForEveryFinishedRecording) {
  Record(StartArgs(@"/v/a.mp4"));
  ASSERT_TRUE(Call("startRecording", StartArgs(@"/v/b.mp4")).success);
  control_->CloseSourceAsync();

  std::vector<std::string> states;
  std::vector<id> results;
  ASSERT_TRUE(RunUntil([&] {
    states.clear();
    results.clear();
    for (id event in events_->values) {
      if ([event isKindOfClass:[NSDictionary class]]) {
        results.push_back(event);
      } else {
        states.push_back(Str(event));
      }
    }
    return results.size() == 2;
  }));
  EXPECT_EQ(Call("stopRecording").error_code, "notRecording")
      << "The recording already finished on its own";
  EXPECT_EQ(states, (std::vector<std::string>{"starting", "recording", "stopping", "idle",
                                              "starting", "recording", "stopping", "idle"}));
  EXPECT_EQ(Str(At(results[0], @"path")), "/v/a.mp4");
  EXPECT_EQ(Str(At(results[0], @"endReason")), "stopRequested");
  EXPECT_EQ(Str(At(results[1], @"path")), "/v/b.mp4");
  EXPECT_EQ(Str(At(results[1], @"endReason")), "sourceClosed");
  EXPECT_EQ(Int(At(results[1], @"durationMicros")), 2'000'000);
  EXPECT_TRUE(events_->errors.empty());
}

TEST_F(ChannelHandlerTest, FailureWhileRecordingIsSentAsAStreamError) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  control_->FailAsync({ErrorCode::kCaptureUnavailable, "display gone", std::nullopt});
  ASSERT_TRUE(RunUntil([&] { return !events_->errors.empty(); }));
  EXPECT_EQ(events_->errors[0].code, ErrorCode::kCaptureUnavailable);
  EXPECT_EQ(Str(events_->values.lastObject), "error");
}

TEST_F(ChannelHandlerTest, TakeScreenshotPassesTheRequestAndReturnsTheResult) {
  screenshots_->result = {"/s/é.webp", 800, 600};
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(FileArg(@"/s/é.webp")));
  ASSERT_TRUE(reply.success) << reply.error_code;
  EXPECT_EQ(Str(At(reply.value, @"path")), "/s/é.webp");
  EXPECT_EQ(Int(At(reply.value, @"width")), 800);
  EXPECT_EQ(Int(At(reply.value, @"height")), 600);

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
  const Reply reply = Call("takeScreenshot", @{@"destination" : ClipboardArg()});
  ASSERT_TRUE(reply.success) << reply.error_code;
  EXPECT_TRUE(IsNull(At(reply.value, @"path")));
  const ScreenshotRequest request = screenshots_->requests().front();
  EXPECT_TRUE(std::holds_alternative<ClipboardDestination>(request.destination));
  EXPECT_TRUE(std::holds_alternative<MonitorTarget>(request.source));
  EXPECT_EQ(request.format, ImageFormat::kPng);
  EXPECT_EQ(request.quality, 90u);
  EXPECT_TRUE(request.show_cursor);
  EXPECT_EQ(request.resolution, VideoResolution::kOriginal);
}

TEST_F(ChannelHandlerTest, TakeScreenshotRejectsInvalidArguments) {
  const auto error = [this](NSString* key, id value) {
    return Call("takeScreenshot", With(ScreenshotArgs(ClipboardArg()), key, value)).error_code;
  };
  EXPECT_EQ(error(@"format", @"gif"), "invalidImageFormat");
  EXPECT_EQ(error(@"quality", @0), "invalidImageFormat");
  EXPECT_EQ(error(@"quality", @101), "invalidImageFormat");
  EXPECT_EQ(error(@"quality", @"best"), "invalidImageFormat");
  EXPECT_EQ(error(@"destination", FileArg(@"")), "invalidOutputPath");
  EXPECT_EQ(error(@"destination", nil), "invalidOutputPath");
  EXPECT_EQ(error(@"source", Monitor(@"")), "monitorNotFound");
  EXPECT_EQ(Call("takeScreenshot").error_code, "invalidOutputPath");
  EXPECT_TRUE(screenshots_->requests().empty());
}

TEST_F(ChannelHandlerTest, TakeScreenshotErrorsReachDart) {
  screenshots_->error = RecorderError{ErrorCode::kFileAccessDenied, "denied", EACCES};
  const Reply reply = Call("takeScreenshot", ScreenshotArgs(FileArg(@"/a.webp")));
  EXPECT_EQ(reply.error_code, "fileAccessDenied");
  EXPECT_EQ(Int(At(reply.details, @"status")), EACCES);
}

TEST_F(ChannelHandlerTest, TakeScreenshotWhileRecordingIsAlreadyRecording) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  EXPECT_EQ(Call("takeScreenshot", ScreenshotArgs(ClipboardArg())).error_code,
            "alreadyRecording");
  EXPECT_TRUE(screenshots_->requests().empty());
  ASSERT_TRUE(Call("stopRecording").success);
  EXPECT_TRUE(Call("takeScreenshot", ScreenshotArgs(ClipboardArg())).success);
}

TEST_F(ChannelHandlerTest, HasScreenRecordingPermissionAsksWithoutRequesting) {
  EXPECT_FALSE(Bool(Call("hasScreenRecordingPermission").value));
  access_->granted = true;
  EXPECT_TRUE(Bool(Call("hasScreenRecordingPermission").value));
  EXPECT_EQ(access_->requests, 0);
}

TEST_F(ChannelHandlerTest, RequestScreenRecordingPermissionReturnsTheAnswer) {
  access_->granted_after_request = false;
  EXPECT_FALSE(Bool(Call("requestScreenRecordingPermission").value));
  access_->granted_after_request = true;
  EXPECT_TRUE(Bool(Call("requestScreenRecordingPermission").value));
  EXPECT_EQ(access_->requests, 2);
}

TEST_F(ChannelHandlerTest, PermissionWorksWhileRecording) {
  ASSERT_TRUE(Call("startRecording", StartArgs()).success);
  access_->granted = true;
  EXPECT_TRUE(Bool(Call("hasScreenRecordingPermission").value));
  EXPECT_TRUE(Call("stopRecording").success);
}

TEST_F(ChannelHandlerTest, PermissionAnswerAfterDestructionIsDropped) {
  access_->hold = true;
  bool replied = false;
  handler_->HandleMethodCall("hasScreenRecordingPermission", nil, [&](id) { replied = true; });
  handler_.reset();
  access_->Release();
  // The main queue is FIFO: once this block ran, the answer was handled.
  bool drained = false;
  bool* drained_flag = &drained;
  dispatch_async(dispatch_get_main_queue(), ^{
    *drained_flag = true;
  });
  ASSERT_TRUE(RunUntil([&] { return drained; }));
  EXPECT_FALSE(replied);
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
