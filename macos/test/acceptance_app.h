// The app the acceptance tests run in (acceptance_main.mm): a borderless
// window with a moving bar above the others and a normal titled window, red
// with a moving white bar, for window and region recordings.
#ifndef DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_APP_H_
#define DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_APP_H_

#import <AppKit/AppKit.h>

#include <string>

namespace desktop_screen_recorder {
namespace test {

inline constexpr char kTestWindowTitle[] = "DSR acceptance window";

// The titled window. Touch it on the main thread only.
NSWindow* TestWindow();

// Runs |block| on the main thread and waits for it.
inline void OnMain(dispatch_block_t block) { dispatch_sync(dispatch_get_main_queue(), block); }

// The path of this program, to start it as a child with --child-window.
const std::string& ProgramPath();

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_MACOS_TEST_ACCEPTANCE_APP_H_
