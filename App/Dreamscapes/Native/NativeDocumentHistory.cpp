#include "NativeDocumentSession.h"
#include "NativeDocumentLayerProjection.h"
#include <algorithm>
#include <limits>
#include <type_traits>
#include <utility>

namespace dreamscapes::native {
namespace {
// Approximate retained capacity, including the large owned raster, video and
// audio buffers. This is a budget for application snapshots, not allocator RSS.
template<class T> void addVector(std::size_t &total,const std::vector<T> &items) {
    const auto limit=std::numeric_limits<std::size_t>::max();
    if (items.capacity()>(limit-total)/sizeof(T)) total=limit;
    else total+=items.capacity()*sizeof(T);
}
std::size_t snapshotBytes(const iiSharedCanvas::Document &document) {
    std::size_t bytes=sizeof(document);
    addVector(bytes,document.assets);addVector(bytes,document.layers);
    addVector(bytes,document.frames);addVector(bytes,document.artboards);
    addVector(bytes,document.audioAssets);addVector(bytes,document.audioTracks);
    for (const auto &audio:document.audioAssets) addVector(bytes,audio.samples);
    for (const auto &track:document.audioTracks) addVector(bytes,track.clips);
    for (const auto &asset:document.assets) std::visit([&](const auto &item) {
        if constexpr (requires {item.pixels.pixels;}) addVector(bytes,item.pixels.pixels);
        if constexpr (requires {item.chunks;}) {
            addVector(bytes,item.chunks);
            for (const auto &chunk:item.chunks) addVector(bytes,chunk.pixels.pixels);
        }
        if constexpr (requires {item.frames;}) {
            addVector(bytes,item.frames);
            for (const auto &frame:item.frames) addVector(bytes,frame.pixels);
        }
        if constexpr (requires {item.paths;}) {
            addVector(bytes,item.paths);
            for (const auto &path:item.paths) addVector(bytes,path.commands);
        }
        if constexpr (requires {item.values;}) addVector(bytes,item.values);
        if constexpr (requires {item.coverage;}) addVector(bytes,item.coverage);
        if constexpr (requires {item.mask;}) addVector(bytes,item.mask);
        if constexpr (requires {item.segments;}) addVector(bytes,item.segments);
        if constexpr (requires {item.samples;}) addVector(bytes,item.samples);
        if constexpr (requires {item.colors;}) addVector(bytes,item.colors);
        if constexpr (requires {item.people;}) addVector(bytes,item.people);
        if constexpr (requires {item.conditional.values;}) {
            addVector(bytes,item.conditional.values);
            if (item.unconditional) addVector(bytes,item.unconditional->values);
        }
    },asset);
    return bytes;
}
}

void DocumentSession::resetHistory(bool isNew) {
    undo_.clear();redo_.clear();historyBytes_=0;
    historyBase_=document_;historyState_=nextHistoryState_=0;
    savedHistoryState_=isNew?std::nullopt:std::optional<std::uint64_t>{0};
    (void)canUndo.set(false);(void)canRedo.set(false);(void)historyStatus.set({});
}

void DocumentSession::acknowledgeHistorySave() {
    historyBase_=document_;
    savedHistoryState_=historyState_;
}

void DocumentSession::rememberEdit() {
    if (!historyBase_ || historyBase_==document_) return;
    const auto generation=documentGeneration.get();
    const auto bytes=snapshotBytes(*historyBase_);
    std::string status;
    for (const auto &state:redo_) historyBytes_-=state.bytes;
    redo_.clear();
    // Never leave older entries reachable across an edit that cannot itself be
    // reversed. The SDK's default limits bound both count and retained bytes.
    if (!historyLimits_.maximumEntries || bytes>historyLimits_.maximumBytes ||
        nextHistoryState_==std::numeric_limits<std::uint64_t>::max()) {
        undo_.clear();historyBytes_=0;
        status="Undo history is unavailable for this edit";
    } else {
        while (!undo_.empty() && (undo_.size()>=historyLimits_.maximumEntries ||
               historyBytes_>historyLimits_.maximumBytes-bytes)) {
            historyBytes_-=undo_.front().bytes;undo_.erase(undo_.begin());
        }
        try {
            undo_.push_back({historyBase_,bytes,historyState_});historyBytes_+=bytes;
        } catch (...) {
            undo_.clear();historyBytes_=0;
            status="Undo history is unavailable for this edit";
        }
    }
    if (nextHistoryState_!=std::numeric_limits<std::uint64_t>::max()) historyState_=++nextHistoryState_;
    else savedHistoryState_.reset();
    historyBase_=document_;
    (void)canUndo.set(!undo_.empty());if (documentGeneration.get()!=generation) return;
    (void)canRedo.set(false);if (documentGeneration.get()!=generation) return;
    (void)historyStatus.set(std::move(status));
}

ii::core::Result<void> DocumentSession::undo() {return restoreHistory(false);}
ii::core::Result<void> DocumentSession::redo() {return restoreHistory(true);}

ii::core::Result<void> DocumentSession::restoreHistory(bool reapply) {
    using ii::core::ErrorCode;
    if (auto valid=editable();!valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_ || selectingArtboard_)
        return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    auto &source=reapply?redo_:undo_;
    auto &destination=reapply?undo_:redo_;
    if (source.empty()) return ii::core::fail(ErrorCode::out_of_range,reapply?"Nothing to redo":"Nothing to undo");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    const auto bytes=snapshotBytes(*document_);
    if (bytes>historyLimits_.maximumBytes) {
        (void)historyStatus.set("This document exceeds the undo memory limit");
        return ii::core::fail(ErrorCode::out_of_range,historyStatus.get());
    }
    struct RestoreGuard final {
        bool &editing,&selecting;
        RestoreGuard(bool &a,bool &b):editing(a),selecting(b) {editing=true;selecting=true;}
        ~RestoreGuard() {editing=false;selecting=false;}
    } guard(editingStructure_,selectingArtboard_);
    try {
        const auto target=source.back();
        while (historyBytes_-target.bytes>historyLimits_.maximumBytes-bytes) {
            if (source.size()>1) {historyBytes_-=source.front().bytes;source.erase(source.begin());}
            else if (!destination.empty()) {historyBytes_-=destination.front().bytes;destination.erase(destination.begin());}
            else break;
        }
        destination.push_back({document_,bytes,historyState_});historyBytes_+=bytes;
        source.pop_back();historyBytes_-=target.bytes;
        const auto generation=documentGeneration.get();
        document_=target.document;historyBase_=document_;historyState_=target.id;
        if (auto projected=projectHistoryState();!projected) return projected;
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
        (void)dirty.set(!savedHistoryState_ || *savedHistoryState_!=historyState_);
        (void)revision.set(revision.get()+1);
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
        (void)visualRevision.set(visualRevision.get()+1);
        (void)canUndo.set(!undo_.empty());
        if (documentGeneration.get()!=generation) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
        (void)canRedo.set(!redo_.empty());
        if (documentGeneration.get()!=generation) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
        (void)historyStatus.set({});
        return {};
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot restore document history",std::current_exception());
    }
}
} // namespace dreamscapes::native
