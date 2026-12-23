#include "x11_window_source.h"

#include <algorithm>
#include <limits>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

using namespace std::chrono_literals;

constexpr auto kFollowInterval = 500ms;
constexpr uint32_t kMinSize = 2;  // The smallest picture a video can show.

}  // namespace

X11WindowSource::X11WindowSource(PlatformWindow window, bool show_cursor)
    : display_(grabber_.display()), query_(display_), composite_(display_) {
  std::optional<ScreenRect> bounds;
  if (window <= std::numeric_limits<xcb_window_t>::max()) {
    window_ = static_cast<xcb_window_t>(window);
    bounds = query_.VisibleBounds(window_);
    FollowFrame();
  }
  if (!bounds || frame_ == XCB_NONE) {
    throw RecorderErrorException(
        ErrorCode::kWindowNotFound,
        "The window was not found. It may have been closed; call getWindows() again.");
  }
  if (!query_.IsViewable(frame_)) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "The window is minimized or on another virtual desktop.");
  }
  size_ = {std::max(bounds->width, kMinSize), std::max(bounds->height, kMinSize)};
  if (show_cursor) cursor_.emplace();
}

X11WindowSource::~X11WindowSource() {
  // Frames that are still in use keep the connection open.
  if (frame_ != XCB_NONE) composite_.Unredirect(frame_);
}

void X11WindowSource::FollowFrame() {
  next_follow_ = Clock::now() + kFollowInterval;
  const xcb_window_t frame = query_.FrameOf(window_);
  if (frame == frame_) return;
  if (frame_ != XCB_NONE) composite_.Unredirect(frame_);
  frame_ = frame != XCB_NONE && composite_.Redirect(frame) ? frame
                                                           : static_cast<xcb_window_t>(XCB_NONE);
}

bool X11WindowSource::HasPointer() const {
  const XcbReply<xcb_query_pointer_reply_t> pointer(xcb_query_pointer_reply(
      display_.get(), xcb_query_pointer(display_.get(), display_.root()), nullptr));
  return pointer && pointer->child == frame_;
}

IPolledSource::Picture X11WindowSource::Poll() {
  Picture picture;
  if (Clock::now() >= next_follow_) FollowFrame();
  const std::optional<ScreenRect> bounds = query_.VisibleBounds(window_);
  if (!bounds) {
    display_.CheckConnection();
    picture.closed = true;
    return picture;
  }
  // Asked for every time: the previous picture is outdated when the window was
  // resized, or hidden and shown again.
  const xcb_pixmap_t pixmap =
      frame_ != XCB_NONE ? composite_.NamePixmap(frame_) : static_cast<xcb_pixmap_t>(XCB_NONE);
  if (pixmap == XCB_NONE) {
    FollowFrame();
    return picture;
  }
  const XcbReply<xcb_get_geometry_reply_t> frame(
      xcb_get_geometry_reply(display_.get(), xcb_get_geometry(display_.get(), frame_), nullptr));
  const XcbReply<xcb_get_geometry_reply_t> image(
      xcb_get_geometry_reply(display_.get(), xcb_get_geometry(display_.get(), pixmap), nullptr));
  if (frame && image) {
    // The frame can be larger than what is visible, e.g. by a shadow. The
    // window may have changed between the requests, so stay inside the image.
    const int32_t left = std::clamp<int32_t>(bounds->x - frame->x, 0, image->width);
    const int32_t top = std::clamp<int32_t>(bounds->y - frame->y, 0, image->height);
    const VideoSize size{std::min<uint32_t>(bounds->width, image->width - left),
                         std::min<uint32_t>(bounds->height, image->height - top)};
    if (size.width >= kMinSize && size.height >= kMinSize) {
      picture.size = size;
      picture.buffer = grabber_.Grab(pixmap, left, top, size);
      if (picture.buffer && cursor_ && HasPointer()) {
        cursor_->DrawOn(picture.buffer.get(), frame->x + left, frame->y + top, size);
      }
    }
  }
  xcb_free_pixmap(display_.get(), pixmap);
  return picture;
}

}  // namespace desktop_screen_recorder
