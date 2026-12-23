#ifndef DESKTOP_SCREEN_RECORDER_CAPABILITIES_H_
#define DESKTOP_SCREEN_RECORDER_CAPABILITIES_H_

namespace desktop_screen_recorder {

// What the plugin can do on this system. Mirrors RecorderCapabilities in Dart.
struct Capabilities {
  bool monitors = false;  // List them and record one by id.
  bool windows = false;   // List them and record one by id.
  bool regions = false;
  bool system_picker = false;
  bool audio = false;
  bool screenshots = false;
  bool hardware_encoder = false;
};

}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_CAPABILITIES_H_
