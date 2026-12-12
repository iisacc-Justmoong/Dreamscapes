#include "Dreamscapes/Native/CanvasPreviewEncoding.h"
#include <iiImageCodec/ImageCodec.h>
#include <algorithm>
#include <array>
#include <iostream>

int main() {
    const std::array<std::uint8_t, 8> pixels{255, 0, 0, 128, 0, 255, 0, 255};
    const auto encoded = dreamscapes::native::encodeCanvasPreview(2, 1, pixels);
    if (!encoded) { std::cerr << encoded.error() << '\n'; return 1; }
    const auto decoded = ii::image::decode(*encoded);
    if (!decoded || decoded->width != 2 || decoded->height != 1 ||
        !std::ranges::equal(decoded->rgba, pixels)) {
        std::cerr << "Canvas preview did not survive both codec generations\n";
        return 1;
    }
    if (dreamscapes::native::encodeCanvasPreview(0, 1, pixels)) {
        std::cerr << "Invalid preview dimensions were accepted\n";
        return 1;
    }
}
