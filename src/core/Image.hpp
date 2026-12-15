#pragma once

#include <cstdint>
#include <vector>

namespace nesto {

/// A decoded picture: 32-bit pixels as LVGL's XRGB8888 keeps them in memory
/// (blue, green, red, unused), row after row with no padding.
struct Image {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;  // width * height

  std::size_t bytes() const { return pixels.size() * sizeof(std::uint32_t); }
};

}  // namespace nesto
