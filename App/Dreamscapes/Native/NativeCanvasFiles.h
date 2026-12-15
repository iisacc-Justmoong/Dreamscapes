#pragma once
#include "NativeDocumentMedia.h"
#include <Document/Document.h>
#include <iiFileProvider>
#include <iiSDKCore>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>

namespace dreamscapes::native {
// Identifies the data fork independently of presentation-only metadata.
// The digest is computed on the file worker and protects content changes that
// preserve both size and modification time. No external file is owned here.
struct CanvasContentIdentity final {
    std::uint64_t device=0,object=0,size=0;
    std::int64_t modifiedSeconds=0,modifiedNanoseconds=0;
    std::string digest;
    friend bool operator==(const CanvasContentIdentity &,const CanvasContentIdentity &)=default;
};
struct CanvasFileVersion final {
    std::filesystem::path path;
    iiFileProvider::ObjectSourceIdentity identity;
    std::uint64_t revision=0;
    bool working=false;
    std::optional<CanvasContentIdentity> content;
    std::uint32_t storageVersion=0;
};
struct CanvasFileResult final {
    iiSharedCanvas::Document document;
    CanvasFileVersion version;
    std::string warning;
    DocumentMediaRead media;
};
// Blocking operations: the application invokes them only on an I/O worker.
// Create is exclusive; save rejects external source replacement or edits.
[[nodiscard]] ii::core::Result<CanvasFileResult> openCanvasFile(const std::filesystem::path &);
// Compose a bounded first-frame thumbnail through the same injected document
// media resolver as the editor. The returned raster owns its pixels.
[[nodiscard]] ii::core::Result<RasterLayer> previewCanvasFile(const std::filesystem::path &);
[[nodiscard]] bool supportsCanvasInput(const std::filesystem::path &);
[[nodiscard]] bool isCanvasImage(const std::filesystem::path &);
[[nodiscard]] ii::core::Result<CanvasFileResult> importCanvasImage(const std::filesystem::path &);
// The worker indexes constant-rate video and stores compressed media in a
// caller-supplied private staging directory. The returned reader owns that
// staging lifetime and may outlive the original input file.
[[nodiscard]] bool videoImportAvailable() noexcept;
[[nodiscard]] bool isCanvasVideo(const std::filesystem::path &);
// Checks the editor's bounded full-frame representation, including its one
// temporary conversion frame. It reads no files and has no side effects; the
// caller retains ownership of its dimensions and frame count.
[[nodiscard]] ii::core::Result<void> validateCanvasVideoBudget(std::uint32_t width,std::uint32_t height,std::uint32_t frames);
[[nodiscard]] ii::core::Result<CanvasFileResult> importCanvasVideo(const std::filesystem::path &,
    std::stop_token={},const std::filesystem::path &stagingRoot={});
[[nodiscard]] ii::core::Result<CanvasFileResult> createCanvasFile(const std::filesystem::path &,const iiSharedCanvas::Document &,
    DocumentMediaRead media={});
[[nodiscard]] ii::core::Result<CanvasFileResult> saveCanvasFile(const CanvasFileVersion &,const iiSharedCanvas::Document &,
    DocumentMediaRead media={});
}
