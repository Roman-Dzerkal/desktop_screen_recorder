#include "x11_composite.h"

#include <sys/uio.h>
#include <xcb/xcbext.h>

#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

// Protocol: /usr/include/X11/extensions/compositeproto.h.
constexpr uint8_t kQueryVersion = 0;
constexpr uint8_t kRedirectWindow = 1;
constexpr uint8_t kUnredirectWindow = 3;
constexpr uint8_t kNameWindowPixmap = 6;
constexpr uint32_t kRedirectAutomatic = 0;

// All requests used here have two 32-bit arguments.
struct Request {
  uint8_t major_opcode;  // XCB fills in the first three.
  uint8_t minor_opcode;
  uint16_t length;
  uint32_t arguments[2];
};
static_assert(sizeof(Request) == 12);

struct VersionReply {
  uint8_t response_type;
  uint8_t pad;
  uint16_t sequence;
  uint32_t length;
  uint32_t major_version;
  uint32_t minor_version;
};

xcb_extension_t composite_extension = {"Composite", 0};

unsigned int Send(xcb_connection_t* connection, uint8_t opcode, bool has_reply, uint32_t first,
                  uint32_t second) {
  Request request{0, 0, 0, {first, second}};
  iovec parts[3] = {};  // XCB uses the two before the request itself.
  parts[2] = {&request, sizeof(request)};
  const xcb_protocol_request_t description{1, &composite_extension, opcode,
                                           static_cast<uint8_t>(!has_reply)};
  return xcb_send_request(connection, XCB_REQUEST_CHECKED, parts + 2, &description);
}

}  // namespace

X11Composite::X11Composite(const XcbDisplay& display) : display_(display) {
  const xcb_query_extension_reply_t* extension =
      xcb_get_extension_data(display_.get(), &composite_extension);
  if (extension && extension->present) {
    const unsigned int sequence = Send(display_.get(), kQueryVersion, /*has_reply=*/true, 0, 4);
    xcb_generic_error_t* raw_error = nullptr;
    const XcbReply<VersionReply> version(
        static_cast<VersionReply*>(xcb_wait_for_reply(display_.get(), sequence, &raw_error)));
    const XcbReply<xcb_generic_error_t> error(raw_error);
    // 0.2 added the pictures of windows.
    if (version && (version->major_version > 0 || version->minor_version >= 2)) return;
  }
  throw RecorderErrorException(
      ErrorCode::kCaptureUnavailable,
      "The X server cannot record single windows (no Composite extension).");
}

bool X11Composite::Redirect(xcb_window_t window) const {
  return display_.Succeeded(
      {Send(display_.get(), kRedirectWindow, false, window, kRedirectAutomatic)});
}

void X11Composite::Unredirect(xcb_window_t window) const {
  display_.Succeeded({Send(display_.get(), kUnredirectWindow, false, window, kRedirectAutomatic)});
}

xcb_pixmap_t X11Composite::NamePixmap(xcb_window_t window) const {
  const xcb_pixmap_t pixmap = xcb_generate_id(display_.get());
  return display_.Succeeded({Send(display_.get(), kNameWindowPixmap, false, window, pixmap)})
             ? pixmap
             : XCB_NONE;
}

}  // namespace desktop_screen_recorder
