#include "channel_handler.h"

#include <utility>
#include <variant>

#include "channel_codec.h"
#include "error_from_exception.h"

namespace desktop_screen_recorder {

namespace {

void ReplySuccess(const ChannelHandler::Reply& reply, const FlValuePtr& value = nullptr) {
  g_autoptr(FlMethodResponse) response =
      FL_METHOD_RESPONSE(fl_method_success_response_new(value.get()));
  reply(response);
}

void ReplyError(const ChannelHandler::Reply& reply, const RecorderError& error) {
  g_autoptr(FlMethodResponse) response = FL_METHOD_RESPONSE(fl_method_error_response_new(
      ErrorCodeName(error.code), error.message.c_str(), ErrorDetails(error).get()));
  reply(response);
}

// Success without a value, or |error|.
void ReplyDone(const ChannelHandler::Reply& reply, const std::optional<RecorderError>& error) {
  if (error) {
    ReplyError(reply, *error);
  } else {
    ReplySuccess(reply);
  }
}

// Replies with |provider|'s list, or with the reason why it has none.
template <typename Provider>
void ReplyList(const ChannelHandler::Reply& reply, const Provider& provider) {
  FlValuePtr list;
  try {
    list = ToFlValue(provider.List());
  } catch (...) {
    ReplyError(reply, ErrorFromCurrentException(ErrorCode::kCaptureUnavailable));
    return;
  }
  ReplySuccess(reply, list);
}

}  // namespace

ChannelHandler::ChannelHandler(std::unique_ptr<IUiDispatcher> dispatcher,
                               std::unique_ptr<IEventSink> events,
                               std::shared_ptr<const IMonitorProvider> monitors,
                               std::shared_ptr<const IWindowProvider> windows,
                               std::shared_ptr<const IAudioDeviceProvider> audio_devices,
                               std::shared_ptr<IScreenshotTaker> screenshots,
                               RecorderController::SessionFactory session_factory)
    : dispatcher_(std::move(dispatcher)),
      events_(std::move(events)),
      monitors_(std::move(monitors)),
      windows_(std::move(windows)),
      audio_devices_(std::move(audio_devices)),
      screenshots_(std::move(screenshots)),
      controller_(std::make_unique<RecorderController>(
          std::move(session_factory),
          [this](RecordingState state, const RecorderError* async_error) {
            OnStateChanged(state, async_error);
          },
          [this](const RecordingResult& result) { OnRecordingFinished(result); })) {}

void ChannelHandler::HandleMethodCall(std::string_view method, FlValue* arguments, Reply reply) {
  if (method == "getMonitors") {
    ReplyList(reply, *monitors_);
  } else if (method == "getWindows") {
    ReplyList(reply, *windows_);
  } else if (method == "getAudioDevices") {
    ReplyList(reply, *audio_devices_);
  } else if (method == "startRecording") {
    StartRecording(arguments, std::move(reply));
  } else if (method == "stopRecording") {
    StopRecording(std::move(reply));
  } else if (method == "pauseRecording") {
    ReplyDone(reply, controller_->Pause());
  } else if (method == "resumeRecording") {
    ReplyDone(reply, controller_->Resume());
  } else if (method == "takeScreenshot") {
    TakeScreenshot(arguments, std::move(reply));
  } else if (method == "getState") {
    ReplySuccess(reply, FlValuePtr(fl_value_new_string(RecordingStateName(controller_->state()))));
  } else {
    g_autoptr(FlMethodResponse) response =
        FL_METHOD_RESPONSE(fl_method_not_implemented_response_new());
    reply(response);
  }
}

void ChannelHandler::StartRecording(FlValue* arguments, Reply reply) {
  auto options = ParseRecordingOptions(arguments);
  if (const auto* error = std::get_if<RecorderError>(&options)) return ReplyError(reply, *error);
  controller_->Start(std::get<RecordingOptions>(std::move(options)),
                     [this, reply = std::move(reply)](std::optional<RecorderError> error) {
                       dispatcher_->Post(
                           [reply, error = std::move(error)] { ReplyDone(reply, error); });
                     });
}

void ChannelHandler::StopRecording(Reply reply) {
  controller_->Stop([this, reply = std::move(reply)](
                        std::variant<RecordingResult, RecorderError> outcome) {
    dispatcher_->Post([reply, outcome = std::move(outcome)] {
      if (const auto* error = std::get_if<RecorderError>(&outcome)) {
        ReplyError(reply, *error);
      } else {
        ReplySuccess(reply, ToFlValue(std::get<RecordingResult>(outcome)));
      }
    });
  });
}

void ChannelHandler::TakeScreenshot(FlValue* arguments, Reply reply) {
  auto parsed = ParseScreenshotRequest(arguments);
  if (const auto* error = std::get_if<RecorderError>(&parsed)) return ReplyError(reply, *error);
  const std::optional<RecorderError> busy = controller_->RunWhenIdle(
      [this, reply, request = std::get<ScreenshotRequest>(std::move(parsed))] {
        std::variant<ScreenshotResult, RecorderError> outcome;
        try {
          outcome = screenshots_->Take(request);
        } catch (...) {
          outcome = ErrorFromCurrentException(ErrorCode::kCaptureUnavailable);
        }
        dispatcher_->Post([reply, outcome = std::move(outcome)] {
          if (const auto* error = std::get_if<RecorderError>(&outcome)) {
            ReplyError(reply, *error);
          } else {
            ReplySuccess(reply, ToFlValue(std::get<ScreenshotResult>(outcome)));
          }
        });
      });
  if (busy) ReplyError(reply, *busy);
}

void ChannelHandler::OnStateChanged(RecordingState state, const RecorderError* async_error) {
  std::optional<RecorderError> error;
  if (async_error) error = *async_error;
  dispatcher_->Post([this, state, error = std::move(error)] {
    events_->Send(FlValuePtr(fl_value_new_string(RecordingStateName(state))).get());
    if (error) events_->SendError(*error);
  });
}

void ChannelHandler::OnRecordingFinished(const RecordingResult& result) {
  dispatcher_->Post([this, result] { events_->Send(ToFlValue(result).get()); });
}

}  // namespace desktop_screen_recorder
