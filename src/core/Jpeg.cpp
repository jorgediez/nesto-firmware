#include "core/Jpeg.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include "tjpgd.h"

namespace nesto {
namespace {

// TJpgDec's working memory: its tables and buffers take about 3.5 KB with
// JD_FASTDECODE 1; JDR_MEM1 if a picture's tables need more.
constexpr std::size_t kPool = 8192;

struct Source {
  const std::uint8_t* data;
  std::size_t size;
  std::size_t at = 0;
  Image* out = nullptr;
};

// TJpgDec reads the stream through this: copies `n` bytes into `buffer`, or
// skips them when `buffer` is null.
std::size_t read(JDEC* jd, std::uint8_t* buffer, std::size_t n) {
  auto* source = static_cast<Source*>(jd->device);
  n = std::min(n, source->size - source->at);
  if (buffer) std::memcpy(buffer, source->data + source->at, n);
  source->at += n;
  return n;
}

// And hands over each block it decoded: blue, green, red per pixel, as
// LVGL's copy of TJpgDec is set up for its own colour formats.
int write(JDEC* jd, void* bitmap, JRECT* rect) {
  Image& image = *static_cast<Source*>(jd->device)->out;
  const auto* bgr = static_cast<const std::uint8_t*>(bitmap);
  for (int y = rect->top; y <= rect->bottom; ++y) {
    std::uint32_t* row = image.pixels.data() + static_cast<std::size_t>(y) * image.width;
    for (int x = rect->left; x <= rect->right; ++x, bgr += 3) {
      row[x] = 0xFF000000u | static_cast<std::uint32_t>(bgr[2]) << 16 |
               static_cast<std::uint32_t>(bgr[1]) << 8 | bgr[0];
    }
  }
  return 1;
}

const char* reason(JRESULT result) {
  switch (result) {
    case JDR_INP: return "the data ends early";
    case JDR_MEM1: return "its tables need more working memory";
    case JDR_FMT1: return "not a JPEG, or a broken one";
    case JDR_FMT2: return "an unsupported JPEG feature";
    case JDR_FMT3: return "not a baseline JPEG (progressive?)";
    default: return "it can't be decoded";
  }
}

}  // namespace

std::optional<Image> decode_jpeg(const std::uint8_t* data, std::size_t size, int max_width,
                                 int max_height, std::string& error) {
  if (!data || size == 0) {
    error = "no data";
    return std::nullopt;
  }
  std::vector<std::uint8_t> pool(kPool);
  Image image;
  Source source{data, size, 0, &image};
  JDEC jd{};
  JRESULT result = jd_prepare(&jd, read, pool.data(), pool.size(), &source);
  if (result != JDR_OK) {
    error = reason(result);
    return std::nullopt;
  }
  if (jd.width == 0 || jd.height == 0 || jd.width > max_width || jd.height > max_height) {
    error = std::to_string(jd.width) + "x" + std::to_string(jd.height) + " is bigger than " +
            std::to_string(max_width) + "x" + std::to_string(max_height);
    return std::nullopt;
  }
  image.width = jd.width;
  image.height = jd.height;
  image.pixels.assign(static_cast<std::size_t>(image.width) * image.height, 0xFF000000u);
  result = jd_decomp(&jd, write, 0);
  if (result != JDR_OK) {
    error = reason(result);
    return std::nullopt;
  }
  return image;
}

}  // namespace nesto
