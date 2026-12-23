#include "x11_window_provider.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <system_error>

#include "x11_window_query.h"

namespace desktop_screen_recorder {

namespace {

std::string ProcessName(uint32_t id) {
  if (id == 0) return {};
  const std::filesystem::path process = "/proc/" + std::to_string(id);
  std::error_code error;
  std::string name = std::filesystem::read_symlink(process / "exe", error).filename().string();
  if (error) {
    // The process of another user: its name may be cut to 15 characters.
    std::getline(std::ifstream(process / "comm"), name);
  }
  constexpr std::string_view kDeleted = " (deleted)";  // The app was updated.
  if (name.ends_with(kDeleted)) name.resize(name.size() - kDeleted.size());
  return name;
}

}  // namespace

std::vector<WindowInfo> X11WindowProvider::List() const {
  const XcbDisplay display;
  const X11WindowQuery query(display);
  std::vector<WindowInfo> result;
  for (const xcb_window_t window : query.List()) {
    if (!query.IsForTaskbar(window) || !query.IsOnCurrentDesktop(window)) continue;
    std::string title = query.Title(window);
    const std::optional<ScreenRect> bounds = query.VisibleBounds(window);
    if (title.empty() || !bounds) continue;
    result.push_back({window, std::move(title), ProcessName(query.ProcessId(window)), bounds->x,
                      bounds->y, bounds->width, bounds->height, query.IsMinimized(window)});
  }
  return result;
}

}  // namespace desktop_screen_recorder
