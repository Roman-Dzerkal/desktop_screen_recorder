#include "src/cursor_overlay.h"

#include <gtest/gtest.h>

#include <vector>

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr VideoSize kSize{4, 3};

struct Image {
  std::vector<uint8_t> bytes = std::vector<uint8_t>(kSize.width * kSize.height * 4, 100);

  void Draw(const CursorImage& cursor) {
    DrawCursor(cursor, bytes.data(), kSize.width * 4, kSize);
  }
  int Channel(int x, int y, int channel) const {
    return bytes.at((y * kSize.width + x) * 4 + channel);
  }
  int Changed() const {
    int count = 0;
    for (size_t i = 0; i < bytes.size(); i += 4) count += bytes[i] != 100;
    return count;
  }
};

}  // namespace

TEST(CursorOverlayTest, BlendsPremultipliedPixels) {
  Image image;
  image.Draw({1, 1, 3, 1, {0xFF0A141E, 0x80400000, 0x00000000}});
  // Opaque: replaced. In the order B, G, R.
  EXPECT_EQ(image.Channel(1, 1, 0), 0x1E);
  EXPECT_EQ(image.Channel(1, 1, 1), 0x14);
  EXPECT_EQ(image.Channel(1, 1, 2), 0x0A);
  // Half transparent: color + 100 * 127 / 255.
  EXPECT_EQ(image.Channel(2, 1, 2), 0x40 + 50);
  EXPECT_EQ(image.Channel(2, 1, 0), 50);
  // Transparent: unchanged.
  EXPECT_EQ(image.Channel(3, 1, 0), 100);
}

TEST(CursorOverlayTest, IsClippedToTheImage) {
  const std::vector<uint32_t> white(9, 0xFFFFFFFF);
  Image corner;
  corner.Draw({-2, -1, 3, 3, white});
  EXPECT_EQ(corner.Changed(), 2);  // One column, two rows.
  EXPECT_EQ(corner.Channel(0, 1, 0), 255);

  Image opposite;
  opposite.Draw({3, 2, 3, 3, white});
  EXPECT_EQ(opposite.Changed(), 1);

  Image outside;
  outside.Draw({-5, 0, 3, 3, white});
  outside.Draw({4, 3, 3, 3, white});
  EXPECT_EQ(outside.Changed(), 0);
}

}  // namespace test
}  // namespace desktop_screen_recorder
