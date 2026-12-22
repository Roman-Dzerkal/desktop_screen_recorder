#include "src/edid.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string_view>

namespace desktop_screen_recorder {
namespace test {

namespace {

using Edid = std::array<uint8_t, 128>;

void SetDescriptor(Edid& edid, size_t index, uint8_t type, std::string_view text) {
  uint8_t* descriptor = edid.data() + 54 + index * 18;
  std::fill_n(descriptor, 18, uint8_t{0});
  descriptor[3] = type;
  std::copy(text.begin(), text.end(), descriptor + 5);
}

}  // namespace

TEST(EdidTest, ReadsTheModelName) {
  Edid edid{};
  edid[54] = 1;  // A detailed timing, not a text descriptor.
  SetDescriptor(edid, 1, 0xFF, "SERIAL123\n   ");
  SetDescriptor(edid, 3, 0xFC, "DELL U2720Q\n ");
  EXPECT_EQ(MonitorNameFromEdid(edid.data(), edid.size()), "DELL U2720Q");
}

TEST(EdidTest, AcceptsANameOfFullLength) {
  Edid edid{};
  SetDescriptor(edid, 0, 0xFC, "ABCDEFGHIJKLM");
  EXPECT_EQ(MonitorNameFromEdid(edid.data(), edid.size()), "ABCDEFGHIJKLM");
}

TEST(EdidTest, ReturnsNothingWithoutAName) {
  const Edid edid{};
  EXPECT_EQ(MonitorNameFromEdid(edid.data(), edid.size()), "");
  EXPECT_EQ(MonitorNameFromEdid(edid.data(), 40), "");
  EXPECT_EQ(MonitorNameFromEdid(nullptr, 0), "");
}

}  // namespace test
}  // namespace desktop_screen_recorder
