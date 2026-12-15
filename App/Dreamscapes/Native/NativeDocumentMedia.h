#pragma once

#include <Document/Document.h>
#include <Render/AsyncFrameRenderQueue.h>
#include <File/DocumentFile.h>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace dreamscapes::native {
// A synchronous, caller-granted read of immutable document media. The
// callback owns storage identity and concurrency; consumers cannot open a
// file or retain its output buffer through this interface.
using DocumentMediaRead=std::function<ii::core::Result<std::size_t>(
    std::string_view,std::uint64_t,std::span<std::uint8_t>)>;

// Wrap an already validated document snapshot's media handle. The returned
// function shares that handle and propagates storage errors without guessing.
[[nodiscard]] DocumentMediaRead documentMediaRead(std::shared_ptr<iiSharedCanvas::DocumentMediaReader>);

// Resolve only the video source frames visible at this timeline position.
// Pixels in the result are owned; decoded frames and file access never enter
// the document. The caller supplies a cooperative cancellation predicate.
[[nodiscard]] iiSharedCanvas::AsyncVideoResolution resolveDocumentVideo(
    const iiSharedCanvas::Document &,iiSharedCanvas::FrameIndex,const DocumentMediaRead &,
    const std::function<bool()> &cancelled={});

// Read a bounded interleaved float block in source-sample coordinates. The
// asset's rate, channel count and timestamp base must match the stored stream.
// Timestamps within the stream determine any silent gaps. No output may be
// consumed after a failure. The caller owns the destination and media access.
[[nodiscard]] ii::core::Result<void> readDocumentAudio(const iiSharedCanvas::AudioAsset &,
    std::uint64_t first,std::span<float>,const DocumentMediaRead &,
    const std::function<bool()> &cancelled={});
}
