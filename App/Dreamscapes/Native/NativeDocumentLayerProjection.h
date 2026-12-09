#pragma once

#include "NativeDocumentSession.h"
#include <algorithm>
#include <span>

namespace dreamscapes::native::detail {
// A document without artboards keeps the legacy world-layer projection. With
// artboards, only the selected board's owned layers belong to the editor.
// This is a read-only check over the caller-owned document on its owner thread.
inline bool layerInScope(const iiSharedCanvas::Document &document,std::string_view board,
                         const iiSharedCanvas::Layer &layer) {
    if (document.artboards.empty()) return true;
    const auto &owner=iiSharedCanvas::layerProperties(layer).artboardId;
    return owner && *owner==board;
}
inline bool layerInScope(const iiSharedCanvas::Document &document,std::string_view board,std::string_view id) {
    const auto *layer=iiSharedCanvas::findLayer(document,std::string(id));
    return layer && layerInScope(document,board,*layer);
}

// Copy presentation rows in document order without borrowing document data.
// Reuse still-visible row objects so subscriptions remain valid. The session
// is held weakly by each row and all mutations remain externally orchestrated.
inline std::vector<std::shared_ptr<DocumentLayerRow>> projectLayers(
    const iiSharedCanvas::Document &document,std::string_view board,
    const std::shared_ptr<DocumentSession> &owner,
    std::span<const std::shared_ptr<DocumentLayerRow>> previous={}) {
    std::vector<std::shared_ptr<DocumentLayerRow>> rows;
    rows.reserve(document.layers.size());
    for (const auto &layer:document.layers) {
        if (!layerInScope(document,board,layer)) continue;
        const auto &properties=iiSharedCanvas::layerProperties(layer);
        const auto found=std::ranges::find_if(previous,[&](const auto &row){return row->id==properties.id;});
        if (found!=previous.end()) {rows.push_back(*found);continue;}
        auto row=std::make_shared<DocumentLayerRow>();row->id=properties.id;row->owner=owner;
        (void)row->name.set(properties.name);(void)row->visible.set(properties.visible);
        rows.push_back(std::move(row));
    }
    return rows;
}
} // namespace dreamscapes::native::detail
