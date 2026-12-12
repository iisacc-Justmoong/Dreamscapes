#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

namespace dreamscapes::native {
// Keeps the two image codec generations on opposite sides of this boundary.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string>
encodeCanvasPreview(std::uint32_t width, std::uint32_t height, std::span<const std::uint8_t> rgba);
}
