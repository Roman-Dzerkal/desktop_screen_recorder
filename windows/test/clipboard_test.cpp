// Uses the real clipboard: its text content is restored afterwards, other
// content is lost.

#include <gtest/gtest.h>
#include <windows.h>

#include <optional>
#include <string>
#include <thread>

#include "src/wic_image_encoder.h"
#include "src/win32_clipboard.h"
#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

std::optional<std::wstring> ClipboardText() {
  if (!OpenClipboard(nullptr)) return std::nullopt;
  std::optional<std::wstring> text;
  if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
    if (auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
      text = chars;
      GlobalUnlock(data);
    }
  }
  CloseClipboard();
  return text;
}

void RestoreClipboardText(const std::wstring& text) {
  if (!OpenClipboard(nullptr)) return;
  EmptyClipboard();
  const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
  if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
    memcpy(GlobalLock(memory), text.c_str(), bytes);
    GlobalUnlock(memory);
    if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
  }
  CloseClipboard();
}

class ClipboardTest : public ::testing::Test {
 protected:
  void SetUp() override {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    saved_text_ = ClipboardText();
  }
  void TearDown() override {
    if (saved_text_) RestoreClipboardText(*saved_text_);
  }

  std::optional<std::wstring> saved_text_;
};

}  // namespace

TEST_F(ClipboardTest, PutsTheImageAsDibAndPng) {
  BgraImage image = SolidImage(3, 2, 0, 0, 0);
  image.pixels[0] = 255;  // Top-left pixel blue.
  Win32Clipboard(WicImageEncoder::Png()).SetImage(image);

  ASSERT_TRUE(OpenClipboard(nullptr));
  HANDLE dib = GetClipboardData(CF_DIB);
  HANDLE png = GetClipboardData(RegisterClipboardFormatW(L"PNG"));
  ASSERT_NE(dib, nullptr);
  ASSERT_NE(png, nullptr);

  const auto* header = static_cast<const BITMAPINFOHEADER*>(GlobalLock(dib));
  EXPECT_EQ(header->biWidth, 3);
  EXPECT_EQ(header->biHeight, 2);  // Bottom-up.
  EXPECT_EQ(header->biBitCount, 32);
  const auto* pixels = reinterpret_cast<const uint8_t*>(header + 1);
  EXPECT_EQ(pixels[0], 0);           // Bottom row first.
  EXPECT_EQ(pixels[3 * 4], 255);     // Top-left pixel in the last row.
  GlobalUnlock(dib);

  const auto* png_bytes = static_cast<const uint8_t*>(GlobalLock(png));
  const std::vector<uint8_t> bytes(png_bytes, png_bytes + GlobalSize(png));
  GlobalUnlock(png);
  CloseClipboard();

  ASSERT_TRUE(IsPng(bytes));
  const BgraImage decoded = DecodeWithWic(bytes);
  EXPECT_EQ(decoded.width, 3u);
  EXPECT_EQ(decoded.height, 2u);
  EXPECT_EQ(decoded.pixels, image.pixels);
}

TEST_F(ClipboardTest, BusyClipboardIsFileAccessDenied) {
  // This thread keeps it open. Another app may hold it for a moment.
  bool opened = false;
  for (int attempt = 0; attempt < 100 && !(opened = OpenClipboard(nullptr)); ++attempt) Sleep(10);
  ASSERT_TRUE(opened);
  std::optional<ErrorCode> code;
  std::thread([&code] {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
      Win32Clipboard(WicImageEncoder::Png()).SetImage(SolidImage(2, 2, 0, 0, 0));
    } catch (const RecorderErrorException& e) {
      code = e.error().code;
    }
    winrt::uninit_apartment();
  }).join();
  CloseClipboard();
  EXPECT_EQ(code, ErrorCode::kFileAccessDenied);
}

}  // namespace test
}  // namespace desktop_screen_recorder
