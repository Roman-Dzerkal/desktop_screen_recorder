#ifndef DESKTOP_SCREEN_RECORDER_TEST_FAKE_WINDOW_PROVIDER_H_
#define DESKTOP_SCREEN_RECORDER_TEST_FAKE_WINDOW_PROVIDER_H_

#include <vector>

#include "src/window_provider.h"

namespace desktop_screen_recorder {
namespace test {

// Returns |windows| as set by the test.
class FakeWindowProvider final : public IWindowProvider {
 public:
  std::vector<WindowInfo> List() const override { return windows; }

  std::vector<WindowInfo> windows = {
      {reinterpret_cast<HWND>(static_cast<intptr_t>(0x10010)), L"Untitled - Notepad",
       L"notepad.exe", -8, 100, 1200, 800, false},
      {reinterpret_cast<HWND>(static_cast<intptr_t>(0x20020)), L"\u0417\u0430\u043c\u0435\u0442\u043a\u0438",
       L"", -32000, -32000, 160, 28, true},
  };
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_FAKE_WINDOW_PROVIDER_H_
