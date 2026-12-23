#include "wayland_capture_factory.h"

#include <string>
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

WaylandCaptureFactory::WaylandCaptureFactory(std::shared_ptr<IScreenCastPortal> portal,
                                             std::shared_ptr<const IStreamSource> streams,
                                             std::shared_ptr<IRestoreTokenStore> tokens)
    : portal_(std::move(portal)), streams_(std::move(streams)), tokens_(std::move(tokens)) {}

std::unique_ptr<ICaptureSource> WaylandCaptureFactory::Create(
    const CaptureTarget& target, const CaptureOptions& options) const {
  // Can fail without the user, so before the dialog opens.
  streams_->EnsureAvailable();
  return std::visit([&](const auto& chosen) { return CreateFor(chosen, options); }, target);
}

std::unique_ptr<ICaptureSource> WaylandCaptureFactory::CreateFor(
    const MonitorTarget& target, const CaptureOptions& options) const {
  if (!target.monitor_id.empty()) ThrowNeedsPicker("the monitor");
  ScreenCastRequest request;
  request.show_cursor = options.show_cursor;
  return std::make_unique<ScreenCastCapture>(portal_->Open(request), *streams_);
}

std::unique_ptr<ICaptureSource> WaylandCaptureFactory::CreateFor(const WindowTarget&,
                                                                 const CaptureOptions&) const {
  ThrowNeedsPicker("the window");
}

std::unique_ptr<ICaptureSource> WaylandCaptureFactory::CreateFor(
    const RegionTarget& target, const CaptureOptions& options) const {
  return std::make_unique<RegionCapture>(CreateFor(MonitorTarget{target.monitor_id}, options),
                                         target.rect);
}

std::unique_ptr<ICaptureSource> WaylandCaptureFactory::CreateFor(
    const SystemPickerTarget& target, const CaptureOptions& options) const {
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
