#ifndef DESKTOP_SCREEN_RECORDER_TEST_TEST_WINDOW_H_
#define DESKTOP_SCREEN_RECORDER_TEST_TEST_WINDOW_H_

#include <windows.h>

#include <future>
#include <string>
#include <thread>

namespace desktop_screen_recorder {
namespace test {

// A visible top-level window filled with one color, with its own message
// loop thread, for window capture tests.
class TestWindow {
 public:
  TestWindow(std::wstring title, int width, int height, COLORREF color, DWORD ex_style = 0)
      : title_(std::move(title)) {
    std::promise<HWND> created;
    auto handle = created.get_future();
    thread_ = std::thread([this, width, height, color, ex_style, &created] {
      RegisterClassOnce();
      HWND window = CreateWindowExW(ex_style, kClassName, title_.c_str(),
                                    WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, width, height,
                                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
      if (window) {
        brush_ = CreateSolidBrush(color);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(brush_));
        InvalidateRect(window, nullptr, TRUE);
        UpdateWindow(window);
      }
      created.set_value(window);
      MSG message;
      while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
      if (brush_) DeleteObject(brush_);
    });
    window_ = handle.get();
    // Let DWM compose the window before it is captured.
    Sleep(300);
  }

  ~TestWindow() { Close(); }

  TestWindow(const TestWindow&) = delete;
  TestWindow& operator=(const TestWindow&) = delete;

  HWND handle() const { return window_; }

  // Repaints the client area with |color|.
  void SetColor(COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    HBRUSH old = reinterpret_cast<HBRUSH>(
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(brush)));
    brush_ = brush;
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    if (old) DeleteObject(old);
  }

  // Resizes the outer window (in the units of this thread's DPI awareness).
  void Resize(int width, int height) {
    SetWindowPos(window_, nullptr, 0, 0, width, height,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  }

  // Closes the window like the user would, and waits until it is destroyed.
  void Close() {
    if (!thread_.joinable()) return;
    if (window_) PostMessageW(window_, WM_CLOSE, 0, 0);
    thread_.join();
  }

 private:
  static constexpr wchar_t kClassName[] = L"DesktopScreenRecorderTestWindow";

  static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
      case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT client;
        GetClientRect(window, &client);
        FillRect(dc, &client,
                 reinterpret_cast<HBRUSH>(GetWindowLongPtrW(window, GWLP_USERDATA)));
        EndPaint(window, &paint);
        return 0;
      }
      case WM_ERASEBKGND:
        return 1;  // WM_PAINT fills everything.
      case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
  }

  static void RegisterClassOnce() {
    static const bool registered = [] {
      WNDCLASSEXW window_class{sizeof(window_class)};
      window_class.style = CS_HREDRAW | CS_VREDRAW;
      window_class.lpfnWndProc = WindowProc;
      window_class.hInstance = GetModuleHandleW(nullptr);
      window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      window_class.lpszClassName = kClassName;
      return RegisterClassExW(&window_class) != 0;
    }();
    (void)registered;
  }

  std::wstring title_;
  std::thread thread_;
  HWND window_ = nullptr;
  HBRUSH brush_ = nullptr;
};

}  // namespace test
}  // namespace desktop_screen_recorder

#endif  // DESKTOP_SCREEN_RECORDER_TEST_TEST_WINDOW_H_
