#include "channel_handler.h"

#include <utility>
#include <variant>

#include "channel_codec.h"
#include "error_from_exception.h"
#import "desktop_screen_recorder_core/DSRChannel.h"

namespace desktop_screen_recorder {

namespace {

void ReplyError(const ChannelHandler::Reply& reply, const RecorderError& error) {
  reply(ToChannelError(error));
}

// Success without a value, or |error|.
void ReplyDone(const ChannelHandler::Reply& reply, const std::optional<RecorderError>& error) {
  if (error) {
    ReplyError(reply, *error);
  } else {
    reply(nil);
  }
}

// Replies with |provider|'s list, or with the reason why it has none.
template <typename Provider>
void ReplyList(const ChannelHandler::Reply& reply, const Provider& provider) {
  id list;
  try {
    list = ToChannelValue(provider.List());
  } catch (...) {
    ReplyError(reply, ErrorFromCurrentException(ErrorCode::kCaptureUnavailable));
    return;
  }
  reply(list);
}

}  // namespace

ChannelHandler::ChannelHandler(std::unique_ptr<IUiDispatcher> dispatcher,
                               std::unique_ptr<IEventSink> events, Backend backend)
    : dispatcher_(std::move(dispatcher)),
      events_(std::move(events)),
      backend_(std::move(backend)),
      controller_(std::make_unique<RecorderController>(
          backend_.session_factory,
          [this](RecordingState state, const RecorderError* async_error) {
            OnStateChanged(state, async_error);
          },
          [this](const RecordingResult& result) { OnRecordingFinished(result); })) {}

ChannelHandler::~ChannelHandler() {
  *alive_ = false;
  // The controller waits for its current task, which may wait for the user.
  if (backend_.cancel_waiting) backend_.cancel_waiting();
}

void ChannelHandler::HandleMethodCall(std::string_view method, id arguments, Reply reply) {
  if (method == "getCapabilities") {
    reply(ToChannelValue(backend_.capabilities));
  } else if (method == "getMonitors") {
    ReplyList(reply, *backend_.monitors);
  } else if (method == "getWindows") {
    ReplyList(reply, *backend_.windows);
  } else if (method == "getAudioDevices") {
    ReplyList(reply, *backend_.audio_devices);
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
    reply(@(RecordingStateName(controller_->state())));
  } else if (method == "hasScreenRecordingPermission") {
    backend_.screen_capture_access->Check(ReplyWithPermission(std::move(reply)));
  } else if (method == "requestScreenRecordingPermission") {
    backend_.screen_capture_access->Request(ReplyWithPermission(std::move(reply)));
  } else {
    reply(DSRMethodNotImplemented);
  }
}

void ChannelHandler::StartRecording(id arguments, Reply reply) {
  auto options = ParseRecordingOptions(arguments);
  if (const auto* error = std::get_if<RecorderError>(&options)) return ReplyError(reply, *error);
  controller_->Start(std::get<RecordingOptions>(std::move(options)),
                     [this, reply = std::move(reply)](std::optional<RecorderError> error) {
                       Post([reply, error = std::move(error)] { ReplyDone(reply, error); });
                     });
}

void ChannelHandler::StopRecording(Reply reply) {
  controller_->Stop(
      [this, reply = std::move(reply)](std::variant<RecordingResult, RecorderError> outcome) {
        Post([reply, outcome = std::move(outcome)] {
          if (const auto* error = std::get_if<RecorderError>(&outcome)) {
            ReplyError(reply, *error);
          } else {
            reply(ToChannelValue(std::get<RecordingResult>(outcome)));
          }
        });
      });
}

void ChannelHandler::TakeScreenshot(id arguments, Reply reply) {
  auto parsed = ParseScreenshotRequest(arguments);
  if (const auto* error = std::get_if<RecorderError>(&parsed)) return ReplyError(reply, *error);
  const std::optional<RecorderError> busy = controller_->RunWhenIdle(
      [this, reply, request = std::get<ScreenshotRequest>(std::move(parsed))] {
        std::variant<ScreenshotResult, RecorderError> outcome;
        // The session thread has no autorelease pool of its own.
        @autoreleasepool {
          try {
            outcome = backend_.screenshots->Take(request);
          } catch (...) {
            outcome = ErrorFromCurrentException(ErrorCode::kCaptureUnavailable);
          }
        }
        Post([reply, outcome = std::move(outcome)] {
          if (const auto* error = std::get_if<RecorderError>(&outcome)) {
            ReplyError(reply, *error);
          } else {
            reply(ToChannelValue(std::get<ScreenshotResult>(outcome)));
          }
        });
      });
  if (busy) ReplyError(reply, *busy);
}

IScreenCaptureAccess::Callback ChannelHandler::ReplyWithPermission(Reply reply) {
  // Does not use |this|: the answer may come after the handler is gone.
  return [dispatcher = dispatcher_, alive = alive_, reply = std::move(reply)](bool granted) {
    dispatcher->Post([alive, reply, granted] {
      if (*alive) reply(@(granted));
    });
  };
}

void ChannelHandler::Post(std::function<void()> task) {
  dispatcher_->Post([alive = alive_, task = std::move(task)] {
    if (*alive) task();
  });
}

void ChannelHandler::OnStateChanged(RecordingState state, const RecorderError* async_error) {
  std::optional<RecorderError> error;
  if (async_error) error = *async_error;
  Post([this, state, error = std::move(error)] {
    events_->Send(@(RecordingStateName(state)));
    if (error) events_->SendError(*error);
  });
}

void ChannelHandler::OnRecordingFinished(const RecordingResult& result) {
  Post([this, result] { events_->Send(ToChannelValue(result)); });
}

}  // namespace desktop_screen_recorder
