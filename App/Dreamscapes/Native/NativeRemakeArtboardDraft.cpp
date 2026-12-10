#include "NativeRemakeArtboardDraft.h"
#include <cmath>
#include <limits>

namespace dreamscapes::native {
ii::core::Result<RemakeArtboardSpec> parseRemakeArtboardSpec(const vm::Value &value) {
    const double width=vm::number(vm::get(value,"pixelWidth"));
    const double height=vm::number(vm::get(value,"pixelHeight"));
    const auto maximum=double(std::numeric_limits<std::int32_t>::max());
    if (!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||width>maximum||height>maximum ||
        std::floor(width)!=width || std::floor(height)!=height)
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard dimensions are invalid");
    const auto background=vm::text(vm::get(value,"background"));
    std::uint32_t color=0;
    if (background=="White") color=0xffffffffU;
    else if (background=="Black") color=0xff000000U;
    else if (background!="Transparent")
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard background is invalid");
    auto name=vm::text(vm::get(value,"name"));
    if (name.empty()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard name is required");
    return RemakeArtboardSpec{std::move(name),static_cast<std::int32_t>(width),static_cast<std::int32_t>(height),color};
}
ii::core::Result<iiSharedCanvas::Artboard> makeRemakeArtboard(const iiSharedCanvas::Document &document,
    std::string name,std::int32_t width,std::int32_t height,std::uint32_t backgroundArgb) {
    using ii::core::ErrorCode;
    if (name.empty() || width<=0 || height<=0)
        return ii::core::fail(ErrorCode::invalid_argument,"Artboard needs a name and positive dimensions");
    const auto bounds=iiSharedCanvas::documentViewRegion(document);
    if (bounds.extent.width<=0 || bounds.extent.height<=0)
        return ii::core::fail(ErrorCode::invalid_argument,"The document has no bounded placement region");
    const auto x=std::int64_t(bounds.origin.x)+bounds.extent.width;
    const auto y=std::int64_t(bounds.origin.y);
    constexpr auto maximum=std::numeric_limits<std::int32_t>::max();
    constexpr auto minimum=std::numeric_limits<std::int32_t>::min();
    if (x<minimum || x>maximum || x+width>maximum || y<minimum || y+height>maximum)
        return ii::core::fail(ErrorCode::out_of_range,"Artboard placement exceeds the document coordinate range");
    for (std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
        auto id=std::string("artboard.new.")+std::to_string(number);
        if (!iiSharedCanvas::findArtboard(document,id))
            return iiSharedCanvas::Artboard{std::move(id),std::move(name),
                {{static_cast<std::int32_t>(x),static_cast<std::int32_t>(y)},{width,height}},backgroundArgb,true};
    }
    return ii::core::fail(ErrorCode::out_of_range,"Artboard identifiers are exhausted");
}
ii::core::Result<iiSharedCanvas::Document> makeRemakeDocument(const RemakeArtboardSpec &spec) {
    iiSharedCanvas::Document document;
    document.extent={spec.width,spec.height};
    auto board=makeRemakeArtboard(document,spec.name,spec.width,spec.height,spec.background);
    if (!board) return std::unexpected(board.error());
    board->region.origin={0,0};
    document.artboards.push_back(std::move(*board));
    return document;
}
} // namespace dreamscapes::native
