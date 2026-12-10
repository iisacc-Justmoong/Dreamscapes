#pragma once
#include <iiSDKCore>
#include <cstdint>
#include <span>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dreamscapes::native {
// Preserve the PNG pixels and unrelated chunks while replacing this product's
// UTF-8 generation recipe. The input and every chunk checksum are validated.
// Return the bounded, uncompressed recipe written by this product. Invalid
// PNG structure or checksums fail; a valid image without our recipe is empty.
// This pure operation retains no input, performs no file access, and is safe to
// call concurrently on independent immutable byte spans.
[[nodiscard]] ii::core::Result<std::optional<std::string>> readGenerationRecipe(std::span<const std::uint8_t> png);
[[nodiscard]] ii::core::Result<std::vector<std::uint8_t>> addGenerationRecipe(
    std::span<const std::uint8_t> png,std::string_view json);
}
