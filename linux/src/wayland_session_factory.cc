#include "wayland_session_factory.h"

#include <utility>
#include <variant>

#include "region_capture.h"
#include "screen_cast_capture.h"

namespace desktop_screen_recorder {

namespace {

[[noreturn]] void ThrowNeedsPicker(const char* what) {
  throw RecorderErrorException(
      ErrorCode::kUnsupportedPlatform,
      std::string("An app cannot choose ") + what +
          " in a Wayland session. Use SystemPickerSource to let the user choose.");
}

}  // namespace

WaylandSessionFactory::WaylandSessionFactory(std::shared_ptr<IScreenCastPortal> portal,
                                             std::shared_ptr<const IStreamSource> streams,
                                             std::shared_ptr<IRestoreTokenStore> tokens,
                                             AudioSourceFactory audio)
    : portal_(std::move(portal)),
      streams_(std::move(streams)),
      tokens_(std::move(tokens)),
      audio_(std::move(audio)) {}

std::unique_ptr<IRecordingSession> WaylandSessionFactory::Create(
    const RecordingOptions& options) const {
  // Everything that can fail without the user, before the dialog opens.
  SessionAudio audio = BuildAudio(options, audio_);
  streams_->EnsureAvailable();
  return BuildSession(
      std::visit([&](const auto& target) { return CreateCapture(options, target); },
                 options.source),
      std::move(audio), options);
}

std::unique_ptr<ICaptureSource> WaylandSessionFactory::CreateCapture(
    const RecordingOptions& options, const MonitorTarget& target) const {
  if (!target.monitor_id.empty()) ThrowNeedsPicker("the monitor");
  ScreenCastRequest request;
  request.show_cursor = options.show_cursor;
  return std::make_unique<ScreenCastCapture>(portal_->Open(request), *streams_);
}

std::unique_ptr<ICaptureSource> WaylandSessionFactory::CreateCapture(const RecordingOptions&,
                                                                     const WindowTarget&) const {
  ThrowNeedsPicker("the window");
}

std::unique_ptr<ICaptureSource> WaylandSessionFactory::CreateCapture(
    const RecordingOptions& options, const RegionTarget& target) const {
  return std::make_unique<RegionCapture>(CreateCapture(options, MonitorTarget{target.monitor_id}),
                                         target.rect);
}

std::unique_ptr<ICaptureSource> WaylandSessionFactory::CreateCapture(
    const RecordingOptions& options, const SystemPickerTarget& target) const {
  ScreenCastRequest request;
  request.windows = true;
  request.show_cursor = options.show_cursor;
  request.remember = target.reuse_selection;
  if (request.remember) request.restore_token = tokens_->Load();
  auto session = portal_->Open(request);
  // A token works once; the session comes with the next one.
  if (request.remember) tokens_->Save(session->restore_token());
  return std::make_unique<ScreenCastCapture>(std::move(session), *streams_);
}

}  // namespace desktop_screen_recorder
