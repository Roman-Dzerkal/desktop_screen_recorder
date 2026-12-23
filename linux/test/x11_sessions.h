#ifndef DESKTOP_SCREEN_RECORDER_TEST_X11_SESSIONS_H_
#define DESKTOP_SCREEN_RECORDER_TEST_X11_SESSIONS_H_

#include <memory>
#include <utility>

#include "src/linux_session_factory.h"
#include "src/randr_monitor_provider.h"
#include "src/x11_capture_factory.h"

namespace desktop_screen_recorder {
namespace test {

// Records the X11 screen, by default without audio.
inline LinuxSessionFactory X11Sessions(AudioSourceFactory audio = nullptr) {
  return LinuxSessionFactory(
      std::make_shared<X11CaptureFactory>(std::make_shared<RandrMonitorProvider>()),
      std::move(audio));
}

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_X11_SESSIONS_H_
