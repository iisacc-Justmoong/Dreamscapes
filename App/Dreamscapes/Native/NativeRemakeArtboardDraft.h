#pragma once

#include "Dreamscapes/ViewModels/Native/ViewValue.h"
#include <Document/Document.h>
#include <iiSDKCore>
#include <cstdint>
#include <string>

namespace dreamscapes::native {
// Validated user-entered dimensions and presentation values. This value owns
// its name and can be passed between the creation and add-artboard flows.
struct RemakeArtboardSpec final {
    std::string name;
    std::int32_t width,height;
    std::uint32_t background;
};
// Accept only finite integral dimensions and supported background choices;
// invalid input is rejected without allocating or modifying a document.
[[nodiscard]] ii::core::Result<RemakeArtboardSpec> parseRemakeArtboardSpec(const vm::Value &);
// Construct, but do not insert, an artboard next to a caller-owned immutable
// document snapshot. The generated identifier is unique within that snapshot.
// Invalid dimensions, geometry overflow or identity exhaustion return errors.
[[nodiscard]] ii::core::Result<iiSharedCanvas::Artboard> makeRemakeArtboard(
    const iiSharedCanvas::Document &,std::string name,std::int32_t width,std::int32_t height,std::uint32_t backgroundArgb);
// Create a new document with one artboard at its origin. No existing document
// or file is accessed; the caller owns the returned value and its lifetime.
[[nodiscard]] ii::core::Result<iiSharedCanvas::Document> makeRemakeDocument(const RemakeArtboardSpec &);
} // namespace dreamscapes::native
