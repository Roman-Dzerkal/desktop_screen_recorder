#include "edid.h"

namespace desktop_screen_recorder {

namespace {

// The base block ends with four 18-byte descriptors. One of type 0xFC holds
// the name: 13 characters, ended by a line feed and padded with spaces.
constexpr size_t kBlockSize = 128;
constexpr size_t kFirstDescriptor = 54;
constexpr size_t kDescriptorSize = 18;
constexpr size_t kTextOffset = 5;
constexpr uint8_t kNameDescriptor = 0xFC;

}  // namespace

std::string MonitorNameFromEdid(const uint8_t* data, size_t size) {
  if (size < kBlockSize) return {};
  for (size_t i = kFirstDescriptor; i + kDescriptorSize < kBlockSize; i += kDescriptorSize) {
    const uint8_t* descriptor = data + i;
    if (descriptor[0] != 0 || descriptor[1] != 0 || descriptor[3] != kNameDescriptor) continue;
    std::string name;
    for (size_t c = kTextOffset; c < kDescriptorSize; ++c) {
      if (descriptor[c] < 0x20 || descriptor[c] > 0x7E) break;  // Must stay valid UTF-8.
      name += static_cast<char>(descriptor[c]);
    }
    while (!name.empty() && name.back() == ' ') name.pop_back();
    return name;
  }
  return {};
}

}  // namespace desktop_screen_recorder
