#pragma once

#include "NativeDocumentMedia.h"
#include <Document/Document.h>
#include <iiSDKCore>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dreamscapes::native {
// One independently encoded file. The caller owns the bytes and decides where
// to publish them; no filesystem authority is acquired by the renderer.
struct EncodedArtboard final {
    std::string id,filename;
    std::vector<std::uint8_t> bytes;
};

// One caller-ordered canvas and its zero-based image frame. The immutable
// source document remains owned by the caller throughout synchronous rendering.
struct ArtboardExportSelection final {
    std::string id;
    iiSharedCanvas::FrameIndex frame=0;
};

// Optional output canvas. The artboard is uniformly fitted and any remaining
// space stays transparent; omitting it preserves the document's dimensions.
enum class ArtboardExportFormat {png,mp4};
struct ArtboardExportOptions final {
    std::optional<iiSharedCanvas::CanvasExtent> outputExtent;
    bool numberedFiles=false;
    ArtboardExportFormat format=ArtboardExportFormat::png;
    std::size_t firstSequence=1;
};

// Reports whether the linked codec is present and has the supported LGPL-only
// backend. It does not open files, create windows, or mutate the document.
[[nodiscard]] bool videoExportAvailable() noexcept;

// Produce the same ordered, sanitized and unique names for memory and file
// exports. The caller owns the returned names and the input document.
[[nodiscard]] ii::core::Result<std::vector<std::string>> artboardExportFilenames(
    const iiSharedCanvas::Document &,const std::vector<ArtboardExportSelection> &,
    const ArtboardExportOptions &);

// A borrowed, initially empty seekable output. Both callbacks execute on the
// encoding worker and may leave partial data after an error. The caller owns
// cancellation and must discard or atomically publish the output itself.
struct ArtboardVideoOutput final {
    std::function<ii::core::Result<void>(std::span<const std::uint8_t>)> write;
    std::function<ii::core::Result<void>(std::uint64_t)> seek;
};
// Render a whole timeline with its audible audio without retaining either the
// entire encoded movie or its PCM samples. The snapshot and output callbacks
// are borrowed for this synchronous call and are never modified or retained.
[[nodiscard]] ii::core::Result<void> streamArtboardVideo(
    const iiSharedCanvas::Document &,const ArtboardExportSelection &,
    const ArtboardExportOptions &,const ArtboardVideoOutput &,
    const std::function<bool()> &canceled = {},const DocumentMediaRead &media = {});

// Render the specified board IDs from the caller's immutable document at one
// frame. IDs must exist and be unique; invalid input or encoding failure returns
// an error without modifying the document or creating files. The call is
// synchronous and intended for an injected worker, not the UI thread.
[[nodiscard]] ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &,iiSharedCanvas::FrameIndex,const std::vector<std::string> &ids,
    const ArtboardExportOptions &options = {},const DocumentMediaRead &media = {});
// Uses caller selection order and a separately chosen frame for each image.
// Video always covers the document timeline and includes its audible audio.
// Each output is independent; any validation or encoding failure returns an
// error without creating files or mutating the borrowed document.
[[nodiscard]] ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &,const std::vector<ArtboardExportSelection> &,
    const ArtboardExportOptions &options = {},const DocumentMediaRead &media = {});
} // namespace dreamscapes::native
