#ifndef DESKTOP_SCREEN_RECORDER_EDID_H_
#define DESKTOP_SCREEN_RECORDER_EDID_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace desktop_screen_recorder {

// The model name in a monitor's EDID block, e.g. "DELL U2720Q"; empty if it
// has none.
std::string MonitorNameFromEdid(const uint8_t* data, size_t size);

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_EDID_H_
