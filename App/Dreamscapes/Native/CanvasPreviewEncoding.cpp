#include "CanvasPreviewEncoding.h"
#include <iiVisualCodec/ImageCodec.h>
#include <utility>

namespace dreamscapes::native {
std::expected<std::vector<std::uint8_t>, std::string>
encodeCanvasPreview(std::uint32_t width, std::uint32_t height, std::span<const std::uint8_t> rgba) {
    auto encoded = ii::visual::image::encode_png({width, height, ii::visual::image::PixelFormat::rgba8, 0, rgba});
    if (!encoded) return std::unexpected(encoded.error().message);
    return std::move(*encoded);
}
}
