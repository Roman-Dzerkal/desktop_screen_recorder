#include "randr_monitor_provider.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xrandr.h>

#include <algorithm>
#include <cstdlib>
#include <memory>

#include "edid.h"
#include "recorder_error.h"

namespace desktop_screen_recorder {

namespace {

struct DisplayClose {
  void operator()(Display* display) const { XCloseDisplay(display); }
};
using DisplayPtr = std::unique_ptr<Display, DisplayClose>;

struct XFreeDeleter {
  void operator()(void* data) const { XFree(data); }
};

// A connection of our own: the one of GTK belongs to the UI thread.
DisplayPtr OpenDisplay() {
  DisplayPtr display(XOpenDisplay(nullptr));
  if (!display) {
    throw RecorderErrorException(ErrorCode::kCaptureUnavailable,
                                 "The X server could not be reached.");
  }
  return display;
}

std::string AtomName(Display* display, Atom atom) {
  const std::unique_ptr<char, XFreeDeleter> name(XGetAtomName(display, atom));
  return name ? name.get() : "";
}

std::string ModelName(Display* display, RROutput output) {
  const Atom edid = XInternAtom(display, "EDID", True);
  if (edid == None) return {};
  Atom type = None;
  int format = 0;
  unsigned long items = 0;
  unsigned long rest = 0;
  unsigned char* data = nullptr;
  XRRGetOutputProperty(display, output, edid, 0, 128 / 4, False, False, AnyPropertyType, &type,
                       &format, &items, &rest, &data);
  const std::unique_ptr<unsigned char, XFreeDeleter> owned(data);
  return data && type == XA_INTEGER && format == 8 ? MonitorNameFromEdid(data, items)
                                                   : std::string();
}

// Calls |visit| with each active monitor.
template <typename Visit>
void ForEachMonitor(Display* display, Visit visit) {
  int count = 0;
  const std::unique_ptr<XRRMonitorInfo, decltype(&XRRFreeMonitors)> monitors(
      XRRGetMonitors(display, DefaultRootWindow(display), True, &count), XRRFreeMonitors);
  for (int i = 0; monitors && i < count; ++i) {
    const XRRMonitorInfo& monitor = monitors.get()[i];
    if (monitor.width <= 0 || monitor.height <= 0) continue;
    visit(monitor, MonitorInfo{AtomName(display, monitor.name), "", monitor.x, monitor.y,
                               static_cast<uint32_t>(monitor.width),
                               static_cast<uint32_t>(monitor.height), monitor.primary != 0});
  }
}

}  // namespace

std::vector<MonitorInfo> RandrMonitorProvider::List() const {
  const DisplayPtr display = OpenDisplay();
  std::vector<MonitorInfo> result;
  ForEachMonitor(display.get(), [&](const XRRMonitorInfo& monitor, MonitorInfo info) {
    if (monitor.noutput > 0) info.name = ModelName(display.get(), monitor.outputs[0]);
    if (info.name.empty()) info.name = info.id;
    result.push_back(std::move(info));
  });
  // X11 does not need a primary monitor, but an empty id must find one: then
  // it is the one in the top-left corner of the desktop.
  auto primary = std::find_if(result.begin(), result.end(),
                              [](const MonitorInfo& monitor) { return monitor.is_primary; });
  if (primary == result.end()) {
    primary = std::min_element(result.begin(), result.end(),
                               [](const MonitorInfo& a, const MonitorInfo& b) {
                                 return std::abs(a.x) + std::abs(a.y) <
                                        std::abs(b.x) + std::abs(b.y);
                               });
  }
  if (primary != result.end()) {
    primary->is_primary = true;
    std::rotate(result.begin(), primary, primary + 1);
  }
  return result;
}

std::optional<MonitorInfo> FindRandrMonitor(const std::string& id) {
  const DisplayPtr display = OpenDisplay();
  std::optional<MonitorInfo> result;
  ForEachMonitor(display.get(), [&](const XRRMonitorInfo&, const MonitorInfo& info) {
    if (info.id == id) result = info;
  });
  return result;
}

}  // namespace desktop_screen_recorder
