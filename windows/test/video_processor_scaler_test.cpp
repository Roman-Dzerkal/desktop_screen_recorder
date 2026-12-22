// Runs the D3D11 video processor on the real GPU.

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/d3d11_device.h"
#include "src/recorder_error.h"
#include "src/video_processor_scaler.h"

namespace desktop_screen_recorder {
namespace test {

namespace {

constexpr uint32_t kRed = 0xFFFF0000;   // BGRA in memory, ARGB as uint32.
constexpr uint32_t kBlue = 0xFF0000FF;
constexpr uint32_t kGreen = 0xFF00FF00;
constexpr uint32_t kBlack = 0xFF000000;

class VideoProcessorScalerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    device_ = CreateD3D11Device();
    device_->GetImmediateContext(context_.put());
  }

  // A |width| x |height| frame: left half red, right half blue.
  winrt::com_ptr<ID3D11Texture2D> SplitFrame(uint32_t width, uint32_t height) {
    std::vector<uint32_t> pixels(width * height);
    for (uint32_t y = 0; y < height; ++y) {
      for (uint32_t x = 0; x < width; ++x) pixels[y * width + x] = x < width / 2 ? kRed : kBlue;
    }
    return Texture(width, height, pixels.data());
  }

  winrt::com_ptr<ID3D11Texture2D> Texture(uint32_t width, uint32_t height,
                                          const uint32_t* pixels) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    const D3D11_SUBRESOURCE_DATA data{pixels, width * 4, 0};
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(device_->CreateTexture2D(&desc, &data, texture.put()));
    return texture;
  }

  struct Image {
    uint32_t width;
    uint32_t height;
    std::vector<uint32_t> pixels;
    uint32_t At(uint32_t x, uint32_t y) const { return pixels[y * width + x]; }
  };

  Image ReadBack(ID3D11Texture2D* texture) {
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::com_ptr<ID3D11Texture2D> staging;
    winrt::check_hresult(device_->CreateTexture2D(&desc, nullptr, staging.put()));
    context_->CopyResource(staging.get(), texture);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    winrt::check_hresult(context_->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    Image image{desc.Width, desc.Height, std::vector<uint32_t>(desc.Width * desc.Height)};
    for (uint32_t y = 0; y < desc.Height; ++y) {
      memcpy(&image.pixels[y * desc.Width],
             static_cast<const uint8_t*>(mapped.pData) + y * mapped.RowPitch, desc.Width * 4);
    }
    context_->Unmap(staging.get(), 0);
    return image;
  }

  // Colors match within a small tolerance per channel (scaler filtering).
  static bool Near(uint32_t actual, uint32_t expected) {
    for (int shift = 0; shift < 24; shift += 8) {
      const int a = (actual >> shift) & 0xFF;
      const int e = (expected >> shift) & 0xFF;
      if (a - e > 8 || e - a > 8) return false;
    }
    return true;
  }

  winrt::com_ptr<ID3D11Device> device_;
  winrt::com_ptr<ID3D11DeviceContext> context_;
};

}  // namespace

TEST_F(VideoProcessorScalerTest, ScalesDown) {
  auto frame = SplitFrame(256, 128);
  VideoProcessorScaler scaler(device_, {64, 32});
  EXPECT_EQ(scaler.output_size().width, 64u);
  const Image out = ReadBack(scaler.Process(frame.get(), {256, 128}));
  ASSERT_EQ(out.width, 64u);
  ASSERT_EQ(out.height, 32u);
  EXPECT_TRUE(Near(out.At(4, 16), kRed)) << std::hex << out.At(4, 16);
  EXPECT_TRUE(Near(out.At(28, 4), kRed)) << std::hex << out.At(28, 4);
  EXPECT_TRUE(Near(out.At(36, 28), kBlue)) << std::hex << out.At(36, 28);
  EXPECT_TRUE(Near(out.At(60, 16), kBlue)) << std::hex << out.At(60, 16);
}

TEST_F(VideoProcessorScalerTest, CropsToTheRegion) {
  auto frame = SplitFrame(256, 128);
  // The right half only: all blue, scaled from 128x128 up to 64x64 exactly.
  VideoProcessorScaler scaler(device_, {64, 64}, FrameRect{128, 0, 128, 128});
  const Image out = ReadBack(scaler.Process(frame.get(), {256, 128}));
  for (uint32_t y = 0; y < out.height; y += 7) {
    for (uint32_t x = 0; x < out.width; x += 7) {
      ASSERT_TRUE(Near(out.At(x, y), kBlue)) << x << "," << y << ": " << std::hex << out.At(x, y);
    }
  }
}

TEST_F(VideoProcessorScalerTest, LetterboxesOtherAspectRatios) {
  // 4:1 content into a square: black bars above and below.
  std::vector<uint32_t> green(128 * 32, kGreen);
  auto frame = Texture(128, 32, green.data());
  VideoProcessorScaler scaler(device_, {64, 64});
  const Image out = ReadBack(scaler.Process(frame.get(), {128, 32}));
  EXPECT_TRUE(Near(out.At(32, 2), kBlack)) << std::hex << out.At(32, 2);
  EXPECT_TRUE(Near(out.At(32, 32), kGreen)) << std::hex << out.At(32, 32);
  EXPECT_TRUE(Near(out.At(32, 61), kBlack)) << std::hex << out.At(32, 61);
}

TEST_F(VideoProcessorScalerTest, UsesOnlyTheContentArea) {
  // Content is the left 64x64 of a 128x64 texture (e.g. a shrunk window):
  // the blue right half must not appear.
  auto frame = SplitFrame(128, 64);
  VideoProcessorScaler scaler(device_, {32, 32});
  const Image out = ReadBack(scaler.Process(frame.get(), {64, 64}));
  EXPECT_TRUE(Near(out.At(2, 16), kRed)) << std::hex << out.At(2, 16);
  EXPECT_TRUE(Near(out.At(29, 16), kRed)) << std::hex << out.At(29, 16);
}

TEST_F(VideoProcessorScalerTest, HandlesInputSizeChanges) {
  VideoProcessorScaler scaler(device_, {32, 16});
  for (uint32_t width : {256u, 64u, 512u}) {
    SCOPED_TRACE(width);
    auto frame = SplitFrame(width, width / 2);
    const Image out = ReadBack(scaler.Process(frame.get(), {width, width / 2}));
    EXPECT_TRUE(Near(out.At(2, 8), kRed)) << std::hex << out.At(2, 8);
    EXPECT_TRUE(Near(out.At(29, 8), kBlue)) << std::hex << out.At(29, 8);
  }
}

TEST_F(VideoProcessorScalerTest, CropOutsideTheContentGivesBlackFrame) {
  auto frame = SplitFrame(64, 64);
  VideoProcessorScaler scaler(device_, {16, 16}, FrameRect{100, 100, 10, 10});
  const Image out = ReadBack(scaler.Process(frame.get(), {64, 64}));
  EXPECT_TRUE(Near(out.At(8, 8), kBlack)) << std::hex << out.At(8, 8);
}

}  // namespace test
}  // namespace desktop_screen_recorder
