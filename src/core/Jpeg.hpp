#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/Image.hpp"

namespace nesto {

/// Decodes a baseline JPEG (TJpgDec: no progressive or arithmetic coding),
/// colour or greyscale. Refuses, with a reason in `error`, data that isn't
/// such a JPEG and pictures wider than `max_width` or taller than
/// `max_height`, before decoding them.
std::optional<Image> decode_jpeg(const std::uint8_t* data, std::size_t size, int max_width,
                                 int max_height, std::string& error);

}  // namespace nesto
