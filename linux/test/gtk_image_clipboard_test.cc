#include "src/gtk_image_clipboard.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <future>

#include "src/main_context_dispatcher.h"
#include "test/fake_screenshot.h"
#include "test/image_test_utils.h"
#include "test/x11_test_screen.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

using namespace std::chrono_literals;

std::unique_ptr<GtkImageClipboard> CreateClipboard() {
  return std::make_unique<GtkImageClipboard>(std::make_unique<MainContextDispatcher>(),
                                             CreateImageEncoder(ImageFormat::kPng));
}

// Calls SetImage() as the plugin does, on another thread, while this one runs
// the main loop. Returns the error.
std::optional<ErrorCode> Set(GtkImageClipboard& clipboard, const BgraImage& image) {
  auto done = std::async(std::launch::async, [&]() -> std::optional<ErrorCode> {
    try {
      clipboard.SetImage(image);
      return std::nullopt;
    } catch (const RecorderErrorException& e) {
      return e.error().code;
    }
  });
  while (done.wait_for(1ms) != std::future_status::ready) {
    g_main_context_iteration(nullptr, FALSE);
  }
  return done.get();
}

class GtkImageClipboardTest : public X11Test {
 protected:
  void SetUp() override {
    X11Test::SetUp();
    if (IsSkipped()) return;
    ASSERT_TRUE(gtk_init_check(nullptr, nullptr));
  }

  static std::vector<uint8_t> Paste() {
    GtkSelectionData* selection =
        gtk_clipboard_wait_for_contents(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD),
                                        gdk_atom_intern_static_string("image/png"));
    if (!selection) return {};
    const guchar* data = gtk_selection_data_get_data(selection);
    std::vector<uint8_t> bytes(data, data + gtk_selection_data_get_length(selection));
    gtk_selection_data_free(selection);
    return bytes;
  }
};

}  // namespace

TEST_F(GtkImageClipboardTest, OffersTheNewestImage) {
  const auto clipboard = CreateClipboard();
  ASSERT_EQ(Set(*clipboard, SolidImage(20, 10, 1, 2, 3)), std::nullopt);
  ASSERT_EQ(Set(*clipboard, SolidImage(33, 21, 10, 20, 30)), std::nullopt);
  const BgraImage pasted = DecodeImage(Paste(), "pngdec");
  EXPECT_EQ(pasted.width, 33u);
  EXPECT_EQ(pasted.height, 21u);
  EXPECT_TRUE(Near(PixelOf(pasted, 16, 10), {30, 20, 10}, 0));
}

TEST_F(GtkImageClipboardTest, TheImageOutlivesTheObject) {
  auto clipboard = CreateClipboard();
  ASSERT_EQ(Set(*clipboard, SolidImage(1920, 1080, 10, 20, 30)), std::nullopt);
  clipboard.reset();
  EXPECT_EQ(DecodeImage(Paste(), "pngdec").width, 1920u);
  gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), "text", -1);
  EXPECT_TRUE(Paste().empty());
}

// The UI thread waits for the caller of SetImage() when the engine shuts down.
TEST(GtkImageClipboardCancelTest, CancelEndsTheWaitForTheUiThread) {
  auto clipboard = CreateClipboard();
  auto done = std::async(std::launch::async, [&] {
    EXPECT_THROW(clipboard->SetImage(SolidImage(4, 4, 1, 2, 3)), RecorderErrorException);
  });
  EXPECT_EQ(done.wait_for(100ms), std::future_status::timeout);
  clipboard->Cancel();
  ASSERT_EQ(done.wait_for(5s), std::future_status::ready);
  EXPECT_THROW(clipboard->SetImage(SolidImage(4, 4, 1, 2, 3)), RecorderErrorException);
  clipboard.reset();
  while (g_main_context_iteration(nullptr, FALSE)) {
  }
}

}  // namespace test
}  // namespace desktop_screen_recorder
