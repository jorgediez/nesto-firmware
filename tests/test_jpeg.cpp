#include <doctest/doctest.h>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "core/Jpeg.hpp"

using nesto::decode_jpeg;
using nesto::Image;

namespace {

// The pictures in tests/images, made by tools/make_test_images.py.
std::vector<std::uint8_t> read(const std::string& name) {
  const std::string path = std::string(NESTO_TEST_IMAGES_DIR) + "/" + name;
  std::ifstream file(path, std::ios::binary);
  REQUIRE_MESSAGE(file.good(), "can't open " << path);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::optional<Image> decode(const std::string& name, std::string& error, int max = 320) {
  const std::vector<std::uint8_t> data = read(name);
  return decode_jpeg(data.data(), data.size(), max, max, error);
}

int red(std::uint32_t p) { return static_cast<int>(p >> 16 & 0xFF); }
int green(std::uint32_t p) { return static_cast<int>(p >> 8 & 0xFF); }
int blue(std::uint32_t p) { return static_cast<int>(p & 0xFF); }

// Within JPEG's loss of `r`, `g`, `b`.
bool near(std::uint32_t p, int r, int g, int b) {
  constexpr int kSlack = 24;
  return std::abs(red(p) - r) <= kSlack && std::abs(green(p) - g) <= kSlack &&
         std::abs(blue(p) - b) <= kSlack;
}

}  // namespace

TEST_CASE("a colour JPEG decodes to XRGB in memory order") {
  std::string error;
  for (const char* name : {"halves-444.jpg", "halves-420.jpg"}) {
    CAPTURE(name);
    const auto image = decode(name, error);
    REQUIRE_MESSAGE(image, error);
    REQUIRE(image->width == 32);
    REQUIRE(image->height == 16);
    REQUIRE(image->pixels.size() == 32u * 16u);
    // Red on the left, blue on the right; the top byte set.
    const std::uint32_t left = image->pixels[8 * 32 + 4];
    const std::uint32_t right = image->pixels[8 * 32 + 27];
    CHECK_MESSAGE(near(left, 255, 0, 0), std::hex << left);
    CHECK_MESSAGE(near(right, 0, 0, 255), std::hex << right);
    CHECK((left >> 24) == 0xFF);
  }
}

TEST_CASE("a picture of no whole number of blocks fills every pixel") {
  std::string error;
  const auto image = decode("green-21x13.jpg", error);
  REQUIRE_MESSAGE(image, error);
  CHECK(image->width == 21);
  CHECK(image->height == 13);
  for (std::uint32_t p : image->pixels) {
    REQUIRE_MESSAGE(near(p, 0, 200, 0), std::hex << p);
  }
}

TEST_CASE("a greyscale JPEG decodes grey") {
  std::string error;
  const auto image = decode("grey.jpg", error);
  REQUIRE_MESSAGE(image, error);
  const std::uint32_t p = image->pixels[0];
  CHECK_MESSAGE(near(p, 128, 128, 128), std::hex << p);
}

TEST_CASE("a picture bigger than allowed is refused before decoding") {
  std::string error;
  CHECK_FALSE(decode("halves-444.jpg", error, 16));
  CHECK(error == "32x16 is bigger than 16x16");
}

TEST_CASE("progressive JPEGs, other data and cut-off JPEGs are refused") {
  std::string error;
  CHECK_FALSE(decode("progressive.jpg", error));
  CHECK_FALSE(error.empty());

  const std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 0, 0, 0, 0};
  error.clear();
  CHECK_FALSE(decode_jpeg(png.data(), png.size(), 320, 320, error));
  CHECK_FALSE(error.empty());

  std::vector<std::uint8_t> cut = read("halves-444.jpg");
  cut.resize(cut.size() / 2);
  error.clear();
  CHECK_FALSE(decode_jpeg(cut.data(), cut.size(), 320, 320, error));
  CHECK_FALSE(error.empty());

  error.clear();
  CHECK_FALSE(decode_jpeg(nullptr, 0, 320, 320, error));
  CHECK(error == "no data");
}
