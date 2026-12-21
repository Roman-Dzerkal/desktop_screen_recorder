#include <flutter/method_call.h>
#include <flutter/method_result_functions.h>
#include <flutter/standard_method_codec.h>
#include <gtest/gtest.h>
#include <windows.h>

#include <future>
#include <memory>
#include <string>
#include <variant>

#include "desktop_screen_recorder_plugin.h"
#include "src/string_utils.h"
#include "test/fake_recording_session.h"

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
        plugin_(std::make_unique<InlineDispatcher>(), FakeFactory(control_)) {}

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

  static EncodableValue StartArgs(const std::string& path, int32_t fps) {
    return EncodableValue(EncodableMap{
        {EncodableValue("outputPath"), EncodableValue(path)},
        {EncodableValue("fps"), EncodableValue(fps)},
    });
  }

  std::shared_ptr<FakeSessionControl> control_;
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

TEST_F(PluginTest, UnknownMethodIsNotImplemented) {
  EXPECT_TRUE(Call("getPlatformVersion").not_implemented);
}

}  // namespace test
}  // namespace desktop_screen_recorder
