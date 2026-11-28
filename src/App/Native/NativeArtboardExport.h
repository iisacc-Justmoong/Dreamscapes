#pragma once

#include <Document/Document.h>
#include <iiSDKCore>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dreamscapes::native {
// One independently encoded file. The caller owns the bytes and decides where
// to publish them; no filesystem authority is acquired by the renderer.
struct EncodedArtboard final {
    std::string id,filename;
    std::vector<std::uint8_t> bytes;
};

// Optional output canvas. The artboard is uniformly fitted and any remaining
// space stays transparent; omitting it preserves the document's dimensions.
enum class ArtboardExportFormat {png,mp4};
struct ArtboardExportOptions final {
    std::optional<iiSharedCanvas::CanvasExtent> outputExtent;
    bool numberedFiles=false;
    ArtboardExportFormat format=ArtboardExportFormat::png;
};

// Reports whether the linked codec is present and has the supported LGPL-only
// backend. It does not open files, create windows, or mutate the document.
[[nodiscard]] bool videoExportAvailable() noexcept;

// Render the specified board IDs from the caller's immutable document at one
// frame. IDs must exist and be unique; invalid input or encoding failure returns
// an error without modifying the document or creating files. The call is
// synchronous and intended for an injected worker, not the UI thread.
[[nodiscard]] ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &,iiSharedCanvas::FrameIndex,const std::vector<std::string> &ids,
    const ArtboardExportOptions &options = {});
} // namespace dreamscapes::native
