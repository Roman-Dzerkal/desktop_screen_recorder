#include "x11_cursor.h"

#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>

namespace desktop_screen_recorder {

struct X11Cursor::Connection {
  Display* display = XOpenDisplay(nullptr);
  ~Connection() {
    if (display) XCloseDisplay(display);
  }
};

X11Cursor::X11Cursor() : connection_(std::make_unique<Connection>()) {
  int event = 0;
  int error = 0;
  if (!connection_->display || !XFixesQueryExtension(connection_->display, &event, &error)) {
    connection_.reset();
  }
}

X11Cursor::~X11Cursor() = default;

std::optional<CursorImage> X11Cursor::Get() {
  if (!connection_) return std::nullopt;
  const std::unique_ptr<XFixesCursorImage, decltype(&XFree)> image(
      XFixesGetCursorImage(connection_->display), XFree);
  if (!image) return std::nullopt;
  // Each pixel is in an unsigned long, whatever its size.
  return CursorImage{image->x - image->xhot, image->y - image->yhot, image->width, image->height,
                     std::vector<uint32_t>(image->pixels,
                                           image->pixels + size_t{image->width} * image->height)};
}

void X11Cursor::DrawOn(GstBuffer* picture, int32_t x, int32_t y, VideoSize size) {
  std::optional<CursorImage> image = Get();
  if (!image) return;
  image->x -= x;
  image->y -= y;
  GstMapInfo map;
  if (!gst_buffer_map(picture, &map, GST_MAP_READWRITE)) return;
  DrawCursor(*image, map.data, size.width * 4, size);
  gst_buffer_unmap(picture, &map);
}

}  // namespace desktop_screen_recorder
