#include "x11_window_query.h"

#include <glib.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace desktop_screen_recorder {

namespace {

constexpr uint32_t kAllDesktops = 0xFFFFFFFF;
constexpr uint32_t kMaxPropertyWords = 64 * 1024;

std::vector<uint32_t> ToNumbers(const std::string& bytes) {
  std::vector<uint32_t> numbers(bytes.size() / sizeof(uint32_t));
  if (!numbers.empty()) std::memcpy(numbers.data(), bytes.data(), numbers.size() * sizeof(uint32_t));
  return numbers;
}

std::string TakeString(gchar* text) {
  const std::string result = text ? text : "";
  g_free(text);
  return result;
}

bool Contains(const std::vector<uint32_t>& numbers, uint32_t number) {
  return std::find(numbers.begin(), numbers.end(), number) != numbers.end();
}

// The left, right, top and bottom widths of a frame.
struct Extents {
  int64_t left = 0, right = 0, top = 0, bottom = 0;
};

Extents ToExtents(const std::string& bytes) {
  const std::vector<uint32_t> numbers = ToNumbers(bytes);
  // Other apps write them, so do not trust them.
  constexpr uint32_t kMax = std::numeric_limits<uint16_t>::max();
  if (numbers.size() != 4 ||
      std::any_of(numbers.begin(), numbers.end(), [](uint32_t n) { return n > kMax; })) {
    return {};
  }
  return {numbers[0], numbers[1], numbers[2], numbers[3]};
}

}  // namespace

X11WindowQuery::X11WindowQuery(const XcbDisplay& display) : display_(display) {}

xcb_atom_t X11WindowQuery::Intern(const char* name) const {
  const XcbReply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(
      display_.get(),
      xcb_intern_atom(display_.get(), 0, static_cast<uint16_t>(std::strlen(name)), name),
      nullptr));
  return reply ? reply->atom : static_cast<xcb_atom_t>(XCB_NONE);
}

xcb_get_property_cookie_t X11WindowQuery::Request(xcb_window_t window, xcb_atom_t property) const {
  return xcb_get_property(display_.get(), 0, window, property, XCB_GET_PROPERTY_TYPE_ANY, 0,
                          kMaxPropertyWords);
}

X11WindowQuery::Property X11WindowQuery::Receive(xcb_get_property_cookie_t cookie) const {
  const XcbReply<xcb_get_property_reply_t> reply(
      xcb_get_property_reply(display_.get(), cookie, nullptr));
  if (!reply || reply->type == XCB_NONE) return {};
  return {reply->type, std::string(static_cast<const char*>(xcb_get_property_value(reply.get())),
                                   static_cast<size_t>(xcb_get_property_value_length(reply.get())))};
}

X11WindowQuery::Property X11WindowQuery::Get(xcb_window_t window, xcb_atom_t property) const {
  return Receive(Request(window, property));
}

std::vector<uint32_t> X11WindowQuery::GetNumbers(xcb_window_t window, xcb_atom_t property) const {
  return ToNumbers(Get(window, property).bytes);
}

std::vector<xcb_window_t> X11WindowQuery::List() const {
  std::vector<xcb_window_t> windows = GetNumbers(display_.root(), client_list_stacking_);
  // Without stacking, the newest window is the best guess for the topmost.
  if (windows.empty()) windows = GetNumbers(display_.root(), client_list_);
  std::reverse(windows.begin(), windows.end());
  return windows;
}

std::optional<ScreenRect> X11WindowQuery::VisibleBounds(xcb_window_t window) const {
  // All requests are sent before the first answer is awaited.
  const auto geometry_cookie = xcb_get_geometry(display_.get(), window);
  const auto origin_cookie =
      xcb_translate_coordinates(display_.get(), window, display_.root(), 0, 0);
  const auto frame_cookie = Request(window, frame_extents_);
  const auto shadow_cookie = Request(window, gtk_frame_extents_);
  const XcbReply<xcb_get_geometry_reply_t> geometry(
      xcb_get_geometry_reply(display_.get(), geometry_cookie, nullptr));
  const XcbReply<xcb_translate_coordinates_reply_t> origin(
      xcb_translate_coordinates_reply(display_.get(), origin_cookie, nullptr));
  const Extents frame = ToExtents(Receive(frame_cookie).bytes);
  const Extents shadow = ToExtents(Receive(shadow_cookie).bytes);
  if (!geometry || !origin) return std::nullopt;
  const int64_t width =
      int64_t{geometry->width} + frame.left + frame.right - shadow.left - shadow.right;
  const int64_t height =
      int64_t{geometry->height} + frame.top + frame.bottom - shadow.top - shadow.bottom;
  return ScreenRect{static_cast<int32_t>(origin->dst_x - frame.left + shadow.left),
                    static_cast<int32_t>(origin->dst_y - frame.top + shadow.top),
                    static_cast<uint32_t>(std::max<int64_t>(width, 0)),
                    static_cast<uint32_t>(std::max<int64_t>(height, 0))};
}

xcb_window_t X11WindowQuery::FrameOf(xcb_window_t window) const {
  while (true) {
    const XcbReply<xcb_query_tree_reply_t> tree(
        xcb_query_tree_reply(display_.get(), xcb_query_tree(display_.get(), window), nullptr));
    if (!tree || tree->parent == XCB_NONE) return XCB_NONE;  // Gone, or the root itself.
    if (tree->parent == tree->root) return window;
    window = tree->parent;
  }
}

bool X11WindowQuery::IsViewable(xcb_window_t window) const {
  const XcbReply<xcb_get_window_attributes_reply_t> attributes(xcb_get_window_attributes_reply(
      display_.get(), xcb_get_window_attributes(display_.get(), window), nullptr));
  return attributes && attributes->map_state == XCB_MAP_STATE_VIEWABLE;
}

std::string X11WindowQuery::Title(xcb_window_t window) const {
  Property title = Get(window, wm_name_);
  if (title.bytes.empty()) title = Get(window, XCB_ATOM_WM_NAME);
  const auto length = static_cast<gssize>(title.bytes.size());
  if (title.type == XCB_ATOM_STRING) {
    return TakeString(g_convert(title.bytes.data(), length, "UTF-8", "ISO-8859-1", nullptr,
                                nullptr, nullptr));
  }
  return TakeString(g_utf8_make_valid(title.bytes.data(), length));
}

uint32_t X11WindowQuery::ProcessId(xcb_window_t window) const {
  char host[256] = {};
  const std::string client = Get(window, XCB_ATOM_WM_CLIENT_MACHINE).bytes;
  // An app on another computer has its process there.
  if (!client.empty() && gethostname(host, sizeof(host) - 1) == 0 &&
      std::strcmp(client.c_str(), host) != 0) {
    return 0;
  }
  const std::vector<uint32_t> process = GetNumbers(window, wm_pid_);
  return process.empty() ? 0 : process[0];
}

bool X11WindowQuery::IsMinimized(xcb_window_t window) const {
  return Contains(GetNumbers(window, wm_state_), state_hidden_);
}

bool X11WindowQuery::IsOnCurrentDesktop(xcb_window_t window) const {
  const std::vector<uint32_t> desktop = GetNumbers(window, wm_desktop_);
  const std::vector<uint32_t> current = GetNumbers(display_.root(), current_desktop_);
  return desktop.empty() || current.empty() || desktop[0] == kAllDesktops ||
         desktop[0] == current[0];
}

bool X11WindowQuery::IsForTaskbar(xcb_window_t window) const {
  if (Contains(GetNumbers(window, wm_state_), state_skip_taskbar_)) return false;
  const std::vector<uint32_t> types = GetNumbers(window, window_type_);
  return types.empty() || Contains(types, type_normal_) || Contains(types, type_dialog_);
}

}  // namespace desktop_screen_recorder
