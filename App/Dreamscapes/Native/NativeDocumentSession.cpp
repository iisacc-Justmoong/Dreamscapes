#include "NativeDocumentSession.h"
#include "NativeDocumentLayerProjection.h"
#include <Document/DocumentEditor.h>
#include <Validation/Validation.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <stdexcept>
#include <utility>

namespace dreamscapes::native {
using ii::core::ErrorCode;
namespace {
// Make a detached presentation snapshot so observers never borrow document storage.
std::vector<DocumentArtboardRow> artboardRows(const iiSharedCanvas::Document &document,std::string_view selected) {
    std::vector<DocumentArtboardRow> rows;
    rows.reserve(document.artboards.size());
    for (const auto &board:document.artboards) {
        const auto size=board.region.extent;
        rows.push_back({board.id,board.name,std::to_string(size.width)+" × "+std::to_string(size.height),board.id==selected});
    }
    return rows;
}
struct ArtboardSelectionGuard final {
    explicit ArtboardSelectionGuard(bool &value) : active(value) {active=true;}
    ~ArtboardSelectionGuard() {active=false;}
    bool &active;
};
}

std::shared_ptr<DocumentSession> DocumentSession::create() {
    return std::shared_ptr<DocumentSession>(new DocumentSession);
}
ii::core::Result<void> DocumentSession::writable() const {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Document session requires its owner thread");
    return {};
}
ii::core::Result<void> DocumentSession::editable() const {
    if (auto valid=writable(); !valid) return valid;
    if (readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"This canvas is open in view-only mode");
    return {};
}
ii::core::Result<void> DocumentSession::setReadOnly(bool value) {
    if (auto valid=writable(); !valid) return valid;
    (void)readOnly.set(value);
    if (readOnly.get()!=value) return {};
    (void)canUndo.set(!value && !undo_.empty());
    if (readOnly.get()!=value) return {};
    (void)canRedo.set(!value && !redo_.empty());
    return {};
}
const iiSharedCanvas::Document *DocumentSession::document() const noexcept {return document_.get();}
bool DocumentSession::hasCurrentLayerSelection() const {
    return document_ && selectedLayerGeneration_==documentGeneration.get() && !selectedLayer.get().empty();
}
std::shared_ptr<const iiSharedCanvas::Document> DocumentSession::snapshot() const {
    if (owner_!=std::this_thread::get_id()) throw std::logic_error("Document snapshot requires its owner thread");
    return document_;
}
ii::core::Result<void> DocumentSession::detachForEdit(bool visual) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    if (visual && visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Canvas visual revision is exhausted");
    try {
        if (historyBase_==document_ && document_.use_count()==2) {
            // The only other owner is our history baseline: preserve the
            // active document's identity and retain a separate pre-edit copy.
            historyBase_=std::make_shared<iiSharedCanvas::Document>(*document_);
        } else if (document_.use_count()!=1) {
            // External immutable snapshots retain the old document. The
            // active session must detach before any edit can change them.
            document_=std::make_shared<iiSharedCanvas::Document>(*document_);
        }
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot detach the document for editing",std::current_exception());}
    return {};
}
ii::core::Result<void> DocumentSession::attach(iiSharedCanvas::Document document,std::string name,bool isNew,
    DocumentMediaRead media) {
    if (auto valid=writable(); !valid) return valid;
    if (name.empty() || !iiSharedCanvas::validate(document).ok())
        return ii::core::fail(ErrorCode::invalid_argument,"Invalid canvas document");
    const bool requiresMedia=std::ranges::any_of(document.assets,[](const auto &asset) {
        const auto *video=std::get_if<iiSharedCanvas::VideoAsset>(&asset);return video && video->encoded.has_value();
    }) || std::ranges::any_of(document.audioAssets,[](const auto &audio){return audio.encoded.has_value();});
    if (requiresMedia && !media)
        return ii::core::fail(ErrorCode::invalid_argument,"Document media access is unavailable");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max() ||
        documentGeneration.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document identity is exhausted");
    const std::string firstArtboard=document.artboards.empty()?std::string{}:document.artboards.front().id;
    auto entries=detail::projectLayers(document,firstArtboard,shared_from_this());
    auto metadata=document.publicationMetadata;
    auto boardRows=artboardRows(document,firstArtboard);
    const auto width=document.extent.width,height=document.extent.height;
    const auto frames=document.timeline.frameCount;
    try {document_=std::make_shared<iiSharedCanvas::Document>(std::move(document));}
    catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot attach canvas document",std::current_exception());}
    media_=std::move(media);resetHistory(isNew);
    selectedLayerGeneration_=0;
    (void)documentGeneration.set(documentGeneration.get()+1);
    (void)title.set(std::move(name)); (void)dimensions.set(std::to_string(width)+" × "+std::to_string(height)+" px");
    (void)frameCount.set(frames); (void)frame.set(0); (void)selectedLayer.set({});
    (void)publicationTitle.set(metadata?metadata->title:std::string{});
    (void)publicationDescription.set(metadata?metadata->description:std::string{});
    (void)layers.set(std::move(entries)); (void)dirty.set(isNew); (void)hasDocument.set(true);
    (void)selectedArtboard.set(firstArtboard); (void)artboards.set(std::move(boardRows));
    (void)revision.set(revision.get()+1);
    (void)visualRevision.set(visualRevision.get()+1);
    return {};
}
ii::core::Result<void> DocumentSession::selectArtboard(std::string_view id) {
    if (auto valid=writable(); !valid) return valid;
    if (!document_ || id.empty() || !iiSharedCanvas::findArtboard(*document_,std::string(id)))
        return ii::core::fail(ErrorCode::invalid_argument,"Artboard is unavailable");
    if (selectingArtboard_ || editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (selectedArtboard.get()==id) return {};
    ArtboardSelectionGuard guard(selectingArtboard_);
    const auto generation=documentGeneration.get();
    if (!selectedLayer.get().empty()) {
        if (auto cleared=selectLayer({}); !cleared) return cleared;
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during selection");
    }
    auto projected=detail::projectLayers(*document_,id,shared_from_this(),layers.get());
    auto rows=artboardRows(*document_,id);
    (void)layers.set(std::move(projected));
    if (documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The active document changed during selection");
    (void)artboards.set(std::move(rows));
    if (documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The active document changed during selection");
    (void)selectedArtboard.set(std::string(id));
    return {};
}
ii::core::Result<void> DocumentSession::insertArtboard(iiSharedCanvas::Artboard board) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_ || editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() || visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    try {
        ArtboardSelectionGuard guard(selectingArtboard_);
        const auto generation=documentGeneration.get();
        const auto selected=board.id;
        auto candidate=std::make_shared<iiSharedCanvas::Document>(*document_);
        iiSharedCanvas::DocumentEditor editor(*candidate);
        const auto result=editor.insertArtboard(std::move(board));
        if (!result.ok()) return ii::core::fail(ErrorCode::invalid_argument,result.message);
        auto rows=artboardRows(*candidate,selected);
        auto projected=detail::projectLayers(*candidate,selected,shared_from_this(),layers.get());
        document_=std::move(candidate);
        if (auto updated=changed(generation); !updated) return updated;
        if (!selectedLayer.get().empty()) {
            if (auto cleared=selectLayer({}); !cleared) return cleared;
            if (documentGeneration.get()!=generation)
                return ii::core::fail(ErrorCode::cancelled,"The active document changed during insertion");
        }
        (void)layers.set(std::move(projected));
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during insertion");
        (void)artboards.set(std::move(rows));
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during insertion");
        (void)selectedArtboard.set(selected);
        return {};
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot insert an artboard",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::renameArtboard(std::string_view id,std::string name) {
    if (name.find_first_not_of(" \t\r\n")==std::string::npos || !ii::core::valid_utf8(name))
        return ii::core::fail(ErrorCode::invalid_argument,"Artboard name is required and must be valid UTF-8");
    return updateArtboard(id,std::move(name),{});
}
ii::core::Result<void> DocumentSession::moveArtboard(std::string_view id,std::size_t destination) {
    return updateArtboard(id,{},destination);
}
ii::core::Result<void> DocumentSession::setArtboardProperties(std::string_view id,const ArtboardPropertiesPatch &patch) {
    if (auto valid=editable();!valid)return valid;
    if (!document_)return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_ || editingStructure_)return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    const std::string token(id);const auto *board=iiSharedCanvas::findArtboard(*document_,token);
    if(!board)return ii::core::fail(ErrorCode::invalid_argument,"Artboard is unavailable");
    if(patch.name && (patch.name->find_first_not_of(" \t\r\n")==std::string::npos || !ii::core::valid_utf8(*patch.name)))
        return ii::core::fail(ErrorCode::invalid_argument,"Artboard name is required and must be valid UTF-8");
    const bool name=patch.name && *patch.name!=board->name;
    const bool region=patch.region && *patch.region!=board->region;
    const bool background=patch.backgroundArgb && *patch.backgroundArgb!=board->backgroundArgb;
    const bool visible=patch.visible && *patch.visible!=board->visible;
    if(!name && !region && !background && !visible)return {};
    const bool visual=region || background || visible;
    if(revision.get()==std::numeric_limits<std::uint64_t>::max() ||
       (visual && visualRevision.get()==std::numeric_limits<std::uint64_t>::max()))
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    try {
        ArtboardSelectionGuard guard(selectingArtboard_);const auto generation=documentGeneration.get();
        auto candidate=std::make_shared<iiSharedCanvas::Document>(*document_);
        iiSharedCanvas::DocumentEditor editor(*candidate);
        if(name)if(auto result=editor.setArtboardName(token,*patch.name);!result.ok())
            return ii::core::fail(ErrorCode::invalid_argument,result.message);
        if(region)if(auto result=editor.setArtboardRegion(token,*patch.region);!result.ok())
            return ii::core::fail(ErrorCode::invalid_argument,result.message);
        if(background)if(auto result=editor.setArtboardBackground(token,*patch.backgroundArgb);!result.ok())
            return ii::core::fail(ErrorCode::invalid_argument,result.message);
        if(visible)if(auto result=editor.setArtboardVisible(token,*patch.visible);!result.ok())
            return ii::core::fail(ErrorCode::invalid_argument,result.message);
        const auto checked=iiSharedCanvas::validate(*candidate);
        if(!checked.ok())return ii::core::fail(ErrorCode::invalid_argument,checked.issues.front().message);
        auto rows=artboardRows(*candidate,selectedArtboard.get());document_=std::move(candidate);
        if(auto updated=changed(generation,visual);!updated)return updated;
        (void)artboards.set(std::move(rows));
        if(generation!=documentGeneration.get())return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
        return {};
    }catch(...){return ii::core::fail(ErrorCode::failed,"Cannot edit artboard properties",std::current_exception());}
}
// Clone and validate before publication. The selection guard also prevents
// synchronous observers from changing another board while rows are rebuilt.
ii::core::Result<void> DocumentSession::updateArtboard(std::string_view id,std::optional<std::string> name,
                                                        std::optional<std::size_t> destination) {
    if (auto valid=editable();!valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_ || editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    const std::string token(id);const auto *board=iiSharedCanvas::findArtboard(*document_,token);
    if (!board || (destination && *destination>=document_->artboards.size()))
        return ii::core::fail(ErrorCode::invalid_argument,"Artboard or destination is unavailable");
    if ((name && board->name==*name) || (destination && std::size_t(board-document_->artboards.data())==*destination)) return {};
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        (destination && visualRevision.get()==std::numeric_limits<std::uint64_t>::max()))
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    try {
        ArtboardSelectionGuard guard(selectingArtboard_);const auto generation=documentGeneration.get();
        auto candidate=std::make_shared<iiSharedCanvas::Document>(*document_);
        iiSharedCanvas::DocumentEditor editor(*candidate);
        const auto edited=name?editor.setArtboardName(token,std::move(*name)):editor.moveArtboard(token,*destination);
        if (!edited.ok()) return ii::core::fail(ErrorCode::invalid_argument,edited.message);
        const auto checked=iiSharedCanvas::validate(*candidate);
        if (!checked.ok()) return ii::core::fail(ErrorCode::invalid_argument,checked.issues.front().message);
        auto rows=artboardRows(*candidate,selectedArtboard.get());document_=std::move(candidate);
        if (auto updated=changed(generation,bool(destination));!updated) return updated;
        (void)artboards.set(std::move(rows));
        if (generation!=documentGeneration.get()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
        return {};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot edit the artboard",std::current_exception());}
}
ii::core::Result<void> DocumentSession::selectLayer(std::string_view id) {
    if (auto valid=writable(); !valid) return valid;
    if (!document_ || (!id.empty() && std::ranges::none_of(layers.get(),[&](const auto &row){return row->id==id;})))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    if (selectingArtboard_ && !id.empty()) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    const bool outer=!reconcilingSelection_;
    if (outer) reconcilingSelection_=true;
    try {
        selectedLayerGeneration_=documentGeneration.get();
        (void)selectedLayer.set(std::string(id));
        selectionPending_=true;
        if (outer) {
            do {
                selectionPending_=false;
                const auto current=selectedLayer.get();
                // Observers can select another layer or replace the document.
                // Keep the old rows alive until this pass is abandoned.
                const auto rows=layers.get();
                for (const auto &row : rows) {
                    (void)row->selected.set(row->id==current);
                    if (selectionPending_ || selectedLayer.get()!=current) {selectionPending_=true;break;}
                }
            } while (selectionPending_);
            reconcilingSelection_=false;
        }
    } catch (...) {if (outer) reconcilingSelection_=false; throw;}
    return {};
}
ii::core::Result<void> DocumentSession::seek(std::int64_t value) {
    if (auto valid=writable(); !valid) return valid;
    if (!document_ || value<0 || std::uint64_t(value)>=document_->timeline.frameCount)
        return ii::core::fail(ErrorCode::out_of_range,"Frame is outside the document timeline");
    (void)frame.set(value); return {};
}
std::string DocumentSession::canvasTransformStatus() const {
    using namespace iiSharedCanvas;
    if (owner_!=std::this_thread::get_id()) return "Canvas transformation requires its owner thread";
    if (!document_) return "Open a canvas first";
    if (document_->canvasMode!=CanvasMode::Finite || !document_->artboards.empty())
        return "Canvas transformation is unavailable for infinite canvases or artboards";
    for (const auto &layer:document_->layers) {
        const auto &properties=layerProperties(layer);
        if (properties.blendMode==RasterBlendMode::Dissolve)
            return "Canvas transformation is unavailable for dissolve layers";
    }
    return {};
}
ii::core::Result<void> DocumentSession::rotateCanvas(double degrees) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (!std::isfinite(degrees)) return ii::core::fail(ErrorCode::invalid_argument,"Rotation must be finite");
    degrees=std::fmod(degrees,360.0);
    if (degrees==0) return {};
    if (const auto reason=canvasTransformStatus(); !reason.empty()) return ii::core::fail(ErrorCode::unsupported,reason);
    if (editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        const auto angle=degrees*std::numbers::pi/180.0;
        auto snap=[](double value) {
            if (std::abs(value)<1e-12) return 0.0;
            if (std::abs(value-1.0)<1e-12) return 1.0;
            if (std::abs(value+1.0)<1e-12) return -1.0;
            return value;
        };
        const double c=snap(std::cos(angle)),s=snap(std::sin(angle));
        const double w=document_->extent.width,h=document_->extent.height;
        auto bound=[](double value) {
            const auto rounded=std::round(value);
            if (std::abs(value-rounded)<1e-10) value=rounded;
            return std::ceil(value);
        };
        const double newW=bound(std::abs(w*c)+std::abs(h*s));
        const double newH=bound(std::abs(w*s)+std::abs(h*c));
        if (newW<1 || newH<1 || newW>65536 || newH>65536)
            return ii::core::fail(ErrorCode::out_of_range,"Rotated canvas exceeds the supported dimensions");
        const auto width=static_cast<std::int32_t>(newW),height=static_cast<std::int32_t>(newH);
        const double qx=newW/2-c*w/2+s*h/2,qy=newH/2-s*w/2-c*h/2;
        auto candidate=std::make_shared<Document>(*document_);
        DocumentEditor editor(*candidate);
        const auto resized=editor.setCanvasExtent({width,height});
        if (!resized.ok()) return ii::core::fail(ErrorCode::failed,resized.message);
        auto rotate=[&](AffineTransform &t) {
            const auto original=t;
            t.m11=c*original.m11-s*original.m12;t.m21=c*original.m21-s*original.m22;
            t.translationX=c*original.translationX-s*original.translationY+qx;
            t.m12=s*original.m11+c*original.m12;t.m22=s*original.m21+c*original.m22;
            t.translationY=s*original.translationX+c*original.translationY+qy;
        };
        for (auto &layer:candidate->layers) {
            auto &properties=layerProperties(layer);rotate(properties.transform);
            auto rotateMask=[&](LayerMask &mask) {if (!mask.linkedToLayer) rotate(mask.transform);};
            auto &appearance=properties.appearance;
            if (appearance.rasterMask) rotateMask(*appearance.rasterMask);
            if (appearance.vectorMask) rotateMask(*appearance.vectorMask);
            if (appearance.filterMask) rotateMask(*appearance.filterMask);
            for (auto &entry:appearance.maskStack) rotateMask(entry.mask);
        }
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        document_=std::move(candidate);
        (void)dimensions.set(std::to_string(width)+" × "+std::to_string(height)+" px");
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot rotate the canvas",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::mirrorCanvas(bool horizontal) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (const auto reason=canvasTransformStatus(); !reason.empty()) return ii::core::fail(ErrorCode::unsupported,reason);
    if (document_->layers.empty()) return {};
    if (editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        auto candidate=std::make_shared<Document>(*document_);
        const double width=candidate->extent.width,height=candidate->extent.height;
        auto reflect=[&](AffineTransform &transform) {
            if (horizontal) {
                transform.m11=-transform.m11;transform.m21=-transform.m21;
                transform.translationX=width-transform.translationX;
            } else {
                transform.m12=-transform.m12;transform.m22=-transform.m22;
                transform.translationY=height-transform.translationY;
            }
        };
        for (auto &layer:candidate->layers) {
            auto &properties=layerProperties(layer);reflect(properties.transform);
            auto reflectMask=[&](LayerMask &mask) {if (!mask.linkedToLayer) reflect(mask.transform);};
            auto &appearance=properties.appearance;
            if (appearance.rasterMask) reflectMask(*appearance.rasterMask);
            if (appearance.vectorMask) reflectMask(*appearance.vectorMask);
            if (appearance.filterMask) reflectMask(*appearance.filterMask);
            for (auto &entry:appearance.maskStack) reflectMask(entry.mask);
        }
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        document_=std::move(candidate);
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot mirror the canvas",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::resizeCanvasCentered(std::int32_t width,std::int32_t height) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (width<1 || height<1 || width>65536 || height>65536)
        return ii::core::fail(ErrorCode::out_of_range,"Canvas dimensions must be from 1 to 65536 pixels");
    if (width==document_->extent.width && height==document_->extent.height) return {};
    if (const auto reason=canvasTransformStatus(); !reason.empty()) return ii::core::fail(ErrorCode::unsupported,reason);
    if (editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        const auto dx=(double(width)-document_->extent.width)/2.0,dy=(double(height)-document_->extent.height)/2.0;
        auto candidate=std::make_shared<Document>(*document_);
        DocumentEditor editor(*candidate);
        const auto resized=editor.setCanvasExtent({width,height});
        if (!resized.ok()) return ii::core::fail(ErrorCode::failed,resized.message);
        for (auto &layer:candidate->layers) {
            auto &properties=layerProperties(layer);
            auto &transform=properties.transform;
            transform.translationX+=dx;transform.translationY+=dy;
            auto shiftMask=[&](LayerMask &mask) {
                if (!mask.linkedToLayer) {mask.transform.translationX+=dx;mask.transform.translationY+=dy;}
            };
            auto &appearance=properties.appearance;
            if (appearance.rasterMask) shiftMask(*appearance.rasterMask);
            if (appearance.vectorMask) shiftMask(*appearance.vectorMask);
            if (appearance.filterMask) shiftMask(*appearance.filterMask);
            for (auto &entry:appearance.maskStack) shiftMask(entry.mask);
        }
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        document_=std::move(candidate);
        (void)dimensions.set(std::to_string(width)+" × "+std::to_string(height)+" px");
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot resize the canvas",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::changed(std::uint64_t generation,bool visual) {
    auto current=[&] {return documentGeneration.get()==generation;};
    if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
    rememberEdit();
    if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
    (void)dirty.set(true);
    if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    (void)revision.set(revision.get()+1);
    if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
    if (visual) {
        if (visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
            return ii::core::fail(ErrorCode::out_of_range,"Canvas visual revision is exhausted");
        (void)visualRevision.set(visualRevision.get()+1);
        // A visual observer may synchronously attach a different document.
        // The caller must not publish rows from the retired snapshot afterward.
        if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
    }
    return {};
}
// Rebuild detached presentation rows after history swaps the document. Keep
// a selection only while it still belongs to the active artboard; no worker
// borrows these rows or the history snapshot.
ii::core::Result<void> DocumentSession::projectHistoryState() {
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    const auto generation=documentGeneration.get();
    const auto current=[&]{return generation==documentGeneration.get();};
    auto board=selectedArtboard.get();
    if (!document_->artboards.empty() && !iiSharedCanvas::findArtboard(*document_,board))
        board=document_->artboards.front().id;
    if (document_->artboards.empty()) board.clear();
    auto selected=selectedLayer.get();
    if (!selected.empty() && !detail::layerInScope(*document_,board,selected)) selected.clear();
    auto projected=detail::projectLayers(*document_,board,shared_from_this());
    for (const auto &row:projected) (void)row->selected.set(row->id==selected);
    auto boards=artboardRows(*document_,board);
    const auto width=document_->extent.width,height=document_->extent.height;
    const auto count=document_->timeline.frameCount;
    const auto metadata=document_->publicationMetadata;
    selectedLayerGeneration_=selected.empty()?0:generation;
    (void)selectedLayer.set(selected);if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
    (void)selectedArtboard.set(board);if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
    (void)artboards.set(std::move(boards));if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
    (void)layers.set(std::move(projected));if (!current()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
    (void)dimensions.set(std::to_string(width)+" × "+std::to_string(height)+" px");
    (void)frameCount.set(count);(void)frame.set(std::clamp<std::int64_t>(frame.get(),0,std::max<std::int64_t>(0,count-1)));
    (void)publicationTitle.set(metadata?metadata->title:std::string{});
    (void)publicationDescription.set(metadata?metadata->description:std::string{});
    return current()?ii::core::Result<void>{}:ii::core::fail(ErrorCode::cancelled,"The active document changed during undo");
}
ii::core::Result<void> DocumentSession::setLayerVisible(std::string_view id,bool value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    auto row=std::ranges::find_if(layers.get(),[&](const auto &candidate){return candidate->id==id;});
    if (row==layers.get().end()) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    if ((*row)->visible.get()==value) return {};
    const auto selectedRow=*row;
    const auto generation=documentGeneration.get();
    if (auto result=detachForEdit(); !result) return result;
    iiSharedCanvas::DocumentEditor editor(*document_);
    const auto result=editor.setLayerVisible(std::string(id),value);
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    if (result.changed) {(void)selectedRow->visible.set(value);return changed(generation);}
    return {};
}
ii::core::Result<void> DocumentSession::setLayerOpacity(std::string_view id,double value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    if (!detail::layerInScope(*document_,selectedArtboard.get(),id))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    if (!std::isfinite(value) || value<0 || value>1)
        return ii::core::fail(ErrorCode::invalid_argument,"Opacity must be between 0 and 100 percent");
    const auto *layer=iiSharedCanvas::findLayer(*document_,std::string(id));
    if (!layer) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    if (iiSharedCanvas::layerProperties(*layer).opacity==value) return {};
    const auto generation=documentGeneration.get();
    if (auto detached=detachForEdit(); !detached) return detached;
    iiSharedCanvas::DocumentEditor editor(*document_);
    auto result=editor.setLayerOpacity(std::string(id),value);
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    if (result.changed) return changed(generation);
    return {};
}
ii::core::Result<void> DocumentSession::setLayerBlend(std::string_view id,RasterBlendMode value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    if (!detail::layerInScope(*document_,selectedArtboard.get(),id))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    if (value==RasterBlendMode::DestinationOut || static_cast<unsigned>(value)>static_cast<unsigned>(RasterBlendMode::Dissolve))
        return ii::core::fail(ErrorCode::invalid_argument,"Unsupported blend mode");
    const auto *layer=iiSharedCanvas::findLayer(*document_,std::string(id));
    if (!layer) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    if (iiSharedCanvas::layerProperties(*layer).blendMode==value) return {};
    const auto generation=documentGeneration.get();
    if (auto detached=detachForEdit(); !detached) return detached;
    iiSharedCanvas::DocumentEditor editor(*document_);
    auto result=editor.setLayerBlendMode(std::string(id),value);
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    if (result.changed) return changed(generation);
    return {};
}
ii::core::Result<void> DocumentSession::setLayerTransform(std::string_view id,const AffineTransform &value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    if (!detail::layerInScope(*document_,selectedArtboard.get(),id))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    if (!std::isfinite(value.m11) || !std::isfinite(value.m12) || !std::isfinite(value.m21) ||
        !std::isfinite(value.m22) || !std::isfinite(value.translationX) || !std::isfinite(value.translationY))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer transform must be finite");
    const std::string layerId(id);
    const auto *layer=iiSharedCanvas::findLayer(*document_,layerId);
    if (!layer) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    const auto &old=iiSharedCanvas::layerProperties(*layer).transform;
    if (old.m11==value.m11 && old.m12==value.m12 && old.m21==value.m21 && old.m22==value.m22 &&
        old.translationX==value.translationX && old.translationY==value.translationY) return {};
    const auto generation=documentGeneration.get();
    if (auto detached=detachForEdit(); !detached) return detached;
    iiSharedCanvas::DocumentEditor editor(*document_);
    auto result=editor.setLayerTransform(layerId,value);
    if (!result.ok()) return ii::core::fail(ErrorCode::invalid_argument,result.message);
    return result.changed?changed(generation):ii::core::Result<void>{};
}
ii::core::Result<void> DocumentSession::setLayerRange(std::string_view id,std::int64_t first,std::int64_t end) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    if (!detail::layerInScope(*document_,selectedArtboard.get(),id))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    const auto count=std::int64_t(document_->timeline.frameCount);
    if (first<0 || end<=first || end>count) return ii::core::fail(ErrorCode::out_of_range,"Layer range is outside the timeline");
    const auto *layer=iiSharedCanvas::findLayer(*document_,std::string(id));
    if (!layer) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    const auto &range=iiSharedCanvas::layerProperties(*layer).frameRange;
    if ((range?std::int64_t(range->firstFrame):0)==first &&
        (range?std::int64_t(range->lastFrame)+1:count)==end) return {};
    const auto generation=documentGeneration.get();
    std::optional<iiSharedCanvas::LayerFrameRange> next;
    if (first!=0 || end!=count) next=iiSharedCanvas::LayerFrameRange{
        static_cast<iiSharedCanvas::FrameIndex>(first),static_cast<iiSharedCanvas::FrameIndex>(end-1)};
    if (auto detached=detachForEdit(); !detached) return detached;
    iiSharedCanvas::DocumentEditor editor(*document_);
    auto result=editor.setLayerFrameRange(std::string(id),next);
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    if (result.changed) return changed(generation);
    return {};
}
ii::core::Result<void> DocumentSession::moveLayerKey(std::string_view id,LayerKeyKind kind,std::int64_t from,std::int64_t to) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (selectingArtboard_) return ii::core::fail(ErrorCode::busy,"An artboard selection is in progress");
    if (!detail::layerInScope(*document_,selectedArtboard.get(),id))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    if (kind!=LayerKeyKind::source && kind!=LayerKeyKind::motion)
        return ii::core::fail(ErrorCode::invalid_argument,"Unknown keyframe type");
    const auto count=std::int64_t(document_->timeline.frameCount);
    if (from<0 || to<0 || from>=count || to>=count)
        return ii::core::fail(ErrorCode::out_of_range,"Keyframe is outside the timeline");
    const std::string layerId(id);
    const auto *layer=findLayer(*document_,layerId);
    if (!layer || !layerKind(*layer)) return ii::core::fail(ErrorCode::invalid_argument,"Layer cannot edit keyframes");
    const auto &properties=layerProperties(*layer);
    const auto first=properties.frameRange?std::int64_t(properties.frameRange->firstFrame):0;
    const auto end=properties.frameRange?std::int64_t(properties.frameRange->lastFrame)+1:count;
    if (from<first || from>=end || to<first || to>=end)
        return ii::core::fail(ErrorCode::out_of_range,"Keyframe is outside the visible layer range");
    if (kind==LayerKeyKind::source) {
        const auto *source=keyframedLayerSource(*layer);
        if (!source || !std::binary_search(source->frameIndices.begin(),source->frameIndices.end(),FrameIndex(from)))
            return ii::core::fail(ErrorCode::invalid_argument,"Source keyframe is unavailable");
        if (from==0 || to==0) return ii::core::fail(ErrorCode::unsupported,"The source frame-zero anchor must remain in place");
        if (from!=to && std::binary_search(source->frameIndices.begin(),source->frameIndices.end(),FrameIndex(to)))
            return ii::core::fail(ErrorCode::invalid_argument,"A source keyframe already exists at the destination");
    } else {
        const auto &keys=properties.motion;
        if (std::ranges::none_of(keys,[&](const auto &key){return key.frame==FrameIndex(from);}))
            return ii::core::fail(ErrorCode::invalid_argument,"Motion keyframe is unavailable");
        if (from!=to && std::ranges::any_of(keys,[&](const auto &key){return key.frame==FrameIndex(to);}))
            return ii::core::fail(ErrorCode::invalid_argument,"A motion keyframe already exists at the destination");
    }
    if (from==to) return {};
    if (editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        auto candidate=std::make_shared<Document>(*document_);
        DocumentEditor editor(*candidate);
        DocumentEditResult edited;
        if (kind==LayerKeyKind::source) edited=editor.moveKeyframe(layerId,FrameIndex(from),FrameIndex(to));
        else {
            auto keys=properties.motion;
            auto key=std::ranges::find_if(keys,[&](const auto &entry){return entry.frame==FrameIndex(from);});
            key->frame=FrameIndex(to);
            std::ranges::sort(keys,{},&MotionKeyframe::frame);
            edited=editor.setLayerMotion(layerId,std::move(keys));
        }
        if (!edited.ok()) return ii::core::fail(ErrorCode::invalid_argument,edited.message);
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        document_=std::move(candidate);
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot move the keyframe",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::moveLayerRange(std::string_view requested,std::int64_t first,std::int64_t end) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another layer operation is in progress");
    const auto count=std::int64_t(document_->timeline.frameCount);
    if (first<0 || end<=first || end>count) return ii::core::fail(ErrorCode::out_of_range,"Layer range is outside the timeline");
    const std::string id(requested);
    const auto *source=findLayer(*document_,id);
    if (!source || !detail::layerInScope(*document_,selectedArtboard.get(),*source) || !layerKind(*source)) return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    const auto &properties=layerProperties(*source);
    const auto oldFirst=properties.frameRange?std::int64_t(properties.frameRange->firstFrame):0;
    const auto oldEnd=properties.frameRange?std::int64_t(properties.frameRange->lastFrame)+1:count;
    if (end-first!=oldEnd-oldFirst) return ii::core::fail(ErrorCode::invalid_argument,"Moving a layer must preserve its duration");
    const auto shift=first-oldFirst;
    if (!shift) return {};
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        std::vector<KeyframePlacement> keys;
        const auto *keyframed=keyframedLayerSource(*source);
        if (keyframed) {
            keys.reserve(keyframed->frameIndices.size());
            for (const auto frame:keyframed->frameIndices) {
                // IISC requires the first owner at zero; it supplies the held
                // base content even when the visible layer starts later.
                const auto destination=frame==0?std::int64_t{0}:std::int64_t(frame)+shift;
                if ((frame!=0 && destination<=0) || destination>=count)
                    return ii::core::fail(ErrorCode::out_of_range,"Source keys would leave the timeline");
                const auto *owner=findFrame(*document_,frame);
                const auto *key=owner?findKeyframe(*owner,id):nullptr;
                if (!key) return ii::core::fail(ErrorCode::failed,"Layer source keys are inconsistent");
                keys.push_back({static_cast<FrameIndex>(destination),key->assetId});
            }
        }
        auto motion=properties.motion;
        for (auto &key:motion) {
            const auto destination=std::int64_t(key.frame)+shift;
            if (destination<0 || destination>=count)
                return ii::core::fail(ErrorCode::out_of_range,"Motion keys would leave the timeline");
            key.frame=static_cast<FrameIndex>(destination);
        }
        auto candidate=std::make_shared<Document>(*document_);
        DocumentEditor editor(*candidate);
        if (keyframed) {
            const auto result=editor.setKeyframedSource(id,std::move(keys));
            if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
        }
        if (!motion.empty()) {
            const auto result=editor.setLayerMotion(id,std::move(motion));
            if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
        }
        std::optional<LayerFrameRange> range;
        if (first!=0 || end!=count) range=LayerFrameRange{static_cast<FrameIndex>(first),static_cast<FrameIndex>(end-1)};
        const auto result=editor.setLayerFrameRange(id,range);
        if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
        document_=std::move(candidate);
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot move the selected layer",std::current_exception());
    }
}
ii::core::Result<std::string> DocumentSession::createLayer(iiSharedCanvas::LayerKind kind) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return std::unexpected(valid.error());
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    bool bitmap=false,dynamic=false;
    switch (kind) {
    case LayerKind::StaticBitmap:bitmap=true;break;
    case LayerKind::StaticVector:break;
    case LayerKind::DynamicBitmap:bitmap=true;dynamic=true;break;
    case LayerKind::DynamicVector:dynamic=true;break;
    default:return ii::core::fail(ErrorCode::invalid_argument,"Unknown layer type");
    }
    // The installed iiSharedCanvas supports sparse bitmap assets only on
    // infinite canvases. Bound the finite fallback to avoid allocating an
    // unbounded canvas-sized bitmap on the view thread.
    constexpr std::uint64_t finiteBitmapPixelBudget=16ULL*1024*1024;
    const auto *board=document_->artboards.empty()?nullptr:findArtboard(*document_,selectedArtboard.get());
    if (!document_->artboards.empty() && !board)
        return ii::core::fail(ErrorCode::invalid_argument,"Select an artboard first");
    const auto extent=board?board->region.extent:document_->extent;
    if (bitmap && document_->canvasMode==CanvasMode::Finite &&
        std::uint64_t(extent.width)*std::uint64_t(extent.height)>finiteBitmapPixelBudget)
        return ii::core::fail(ErrorCode::out_of_range,"The canvas is too large for an interactive empty bitmap layer");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another layer operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        const auto priorSelection=selectedLayer.get();
        auto candidate=std::make_shared<Document>(*document_);
        auto unique=[&](std::string_view prefix,auto exists) {
            for (std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
                auto value=std::string(prefix)+std::to_string(number);
                if (!exists(value)) return value;
            }
            throw std::overflow_error("Document identity is exhausted");
        };
        const auto id=unique("layer.new.",[&](const auto &value) {
            return findLayer(*candidate,value) || std::ranges::any_of(candidate->audioTracks,[&](const auto &entry){return entry.id==value;});
        });
        const auto asset=unique("asset.new.",[&](const auto &value) {
            return findAsset(*candidate,value) || std::ranges::any_of(candidate->audioAssets,[&](const auto &entry){return entry.id==value;});
        });
        const auto name=unique("Layer ",[&](const auto &value) {
            return std::ranges::any_of(candidate->layers,[&](const auto &entry){return layerProperties(entry).name==value;});
        });
        const auto *selected=findLayer(*candidate,priorSelection);
        const auto position=selected?static_cast<std::size_t>(selected-candidate->layers.data())+1:candidate->layers.size();
        DocumentEditor editor(*candidate);
        const auto insertedAsset=!bitmap?editor.insertVectorAsset(asset,extent,{}):
            candidate->canvasMode==CanvasMode::Infinite?editor.insertChunkedRasterAsset(ChunkedRasterAsset{asset,{}}):
            editor.insertRasterAsset(asset,makeRasterLayer(extent.width,extent.height,0));
        if (!insertedAsset.ok()) return ii::core::fail(ErrorCode::failed,insertedAsset.message);
        LayerProperties properties;properties.id=id;properties.name=name;
        if (board) properties.artboardId=selectedArtboard.get();
        const auto representation=bitmap?LayerRepresentation::Bitmap:LayerRepresentation::Vector;
        const auto insertedLayer=dynamic?editor.insertDynamicLayer(std::move(properties),representation,{{0,asset}},position):
                                          editor.insertStaticLayer(std::move(properties),representation,asset,position);
        if (!insertedLayer.ok()) return ii::core::fail(ErrorCode::failed,insertedLayer.message);
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        auto rows=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),layers.get());
        document_=std::move(candidate);
        (void)layers.set(std::move(rows));
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer creation");
        if (auto edited=changed(generation); !edited) return std::unexpected(edited.error());
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer creation");
        if (selectedLayer.get()==priorSelection) {
            if (auto selectedResult=selectLayer(id); !selectedResult) return std::unexpected(selectedResult.error());
        }
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer creation");
        return id;
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot create the layer",std::current_exception());
    }
}
ii::core::Result<std::string> DocumentSession::insertGeneratedImage(std::uint64_t generation,std::string_view artboard,
    RasterLayer pixels,std::string name) {
    using namespace iiSharedCanvas;
    if (auto valid=editable();!valid) return std::unexpected(valid.error());
    if (!document_ || documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The generation target document is no longer open");
    const auto *board=findArtboard(*document_,std::string(artboard));
    if (!board || pixels.width!=board->region.extent.width || pixels.height!=board->region.extent.height)
        return ii::core::fail(ErrorCode::invalid_argument,"The generated image no longer matches its target artboard");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another document edit is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() || visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    struct Guard {bool &value;explicit Guard(bool &v):value(v){value=true;}~Guard(){value=false;}} guard(editingStructure_);
    try {
        auto candidate=std::make_shared<Document>(*document_);
        auto unique=[&](std::string_view prefix,auto exists) {
            for(std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
                auto value=std::string(prefix)+std::to_string(number);
                if(!exists(value))return value;
            }
            throw std::overflow_error("Document identity is exhausted");
        };
        const auto layer=unique("layer.generated.",[&](const auto &id){return findLayer(*candidate,id) || findAudioTrack(*candidate,id);});
        const auto asset=unique("asset.generated.",[&](const auto &id){return findAsset(*candidate,id) || findAudioAsset(*candidate,id);});
        DocumentEditor editor(*candidate);
        const auto inserted=editor.insertRasterAsset(asset,std::move(pixels));
        if(!inserted.ok())return ii::core::fail(ErrorCode::invalid_argument,inserted.message);
        LayerProperties properties;properties.id=layer;properties.name=name.empty()?"Generated image":std::move(name);
        properties.artboardId=std::string(artboard);
        const auto added=editor.insertStaticLayer(std::move(properties),LayerRepresentation::Bitmap,asset,candidate->layers.size());
        if(!added.ok())return ii::core::fail(ErrorCode::invalid_argument,added.message);
        const auto verified=validate(*candidate);
        if(!verified.ok())return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        auto rows=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),layers.get());
        document_=std::move(candidate);(void)layers.set(std::move(rows));
        if(documentGeneration.get()!=generation)return ii::core::fail(ErrorCode::cancelled,"The active document changed while applying the result");
        if(auto edited=changed(generation);!edited)return std::unexpected(edited.error());
        return layer;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot apply the generated image",std::current_exception());}
}
ii::core::Result<std::string> DocumentSession::insertGeneratedVideo(std::uint64_t generation,std::string_view artboard,
    iiSharedCanvas::VideoAsset video,iiSharedCanvas::FrameIndex start,std::string name,
    std::vector<iiSharedCanvas::AudioAsset> audio,DocumentMediaRead media) {
    using namespace iiSharedCanvas;
    if (auto valid=editable();!valid) return std::unexpected(valid.error());
    if (!document_ || documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The generation target document is no longer open");
    const auto *board=findArtboard(*document_,std::string(artboard));
    const auto sourceFrames=video.encoded ? std::uint64_t(video.encoded->frameCount) : std::uint64_t(video.frames.size());
    if (!board || !sourceFrames || (video.encoded && (!media || video.encoded->extent!=board->region.extent)) ||
        !video.frameRate.numerator || !video.frameRate.denominator ||
        !document_->timeline.frameRate.numerator || !document_->timeline.frameRate.denominator ||
        start>=document_->timeline.frameCount || std::ranges::any_of(video.frames,[&](const auto &pixels) {
            return pixels.width!=board->region.extent.width || pixels.height!=board->region.extent.height;
        })) return ii::core::fail(ErrorCode::invalid_argument,"The generated video no longer matches its target artboard or timeline");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another document edit is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() || visualRevision.get()==std::numeric_limits<std::uint64_t>::max() ||
        sourceFrames>std::numeric_limits<std::uint32_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision or video duration is exhausted");
    // Compare 96-bit rational products exactly without compiler-specific
    // integers or rounding at frame boundaries.
    const auto product=[](std::uint64_t value,std::uint32_t factor) {
        const std::uint64_t low=(value&0xffffffffULL)*factor,high=(value>>32)*factor;
        const std::uint64_t sum=low+(high<<32);
        return std::pair{(high>>32)+(sum<low?1ULL:0ULL),sum};
    };
    const auto docRate=document_->timeline.frameRate;
    const auto numerator=product(std::uint64_t(docRate.numerator)*video.frameRate.denominator,
                                 static_cast<std::uint32_t>(sourceFrames));
    const auto denominator=std::uint64_t(docRate.denominator)*video.frameRate.numerator;
    const auto limit=std::numeric_limits<FrameIndex>::max()-start;
    if (!limit || product(denominator,limit)<numerator)
        return ii::core::fail(ErrorCode::out_of_range,"Generated video exceeds the document timeline limit");
    FrameIndex low=1,high=limit;
    while (low<high) {
        const auto middle=low+(high-low)/2;
        if (product(denominator,middle)<numerator) low=middle+1; else high=middle;
    }
    const auto end=static_cast<FrameIndex>(start+low);
    struct Guard {bool &value;explicit Guard(bool &v):value(v){value=true;}~Guard(){value=false;}} guard(editingStructure_);
    try {
        auto candidate=std::make_shared<Document>(*document_);
        std::set<std::string,std::less<>> importedIds,existingIds;
        auto collect=[&](const Document &value,auto &ids) {
            for (const auto &entry:value.assets) if (const auto *item=std::get_if<VideoAsset>(&entry);item && item->encoded) {
                ids.insert(item->encoded->mediaId);ids.insert(item->encoded->timestampIndexMediaId);
            }
            for (const auto &item:value.audioAssets) if (item.encoded) ids.insert(item.encoded->mediaId);
        };
        collect(*candidate,existingIds);
        if (video.encoded) {importedIds.insert(video.encoded->mediaId);importedIds.insert(video.encoded->timestampIndexMediaId);}
        for (const auto &item:audio) if (item.encoded) importedIds.insert(item.encoded->mediaId);
        if ((!importedIds.empty() && !media) || std::ranges::any_of(importedIds,[&](const auto &id){return existingIds.contains(id);}))
            return ii::core::fail(ErrorCode::invalid_argument,"Generated media is unavailable or conflicts with this document");
        auto combined=media_;
        if (!importedIds.empty()) {
            combined=[prior=media_,next=std::move(media),ids=std::move(importedIds)](
                std::string_view id,std::uint64_t offset,std::span<std::uint8_t> output)->ii::core::Result<std::size_t> {
                if (ids.contains(id)) return next(id,offset,output);
                if (prior) return prior(id,offset,output);
                return ii::core::fail(ErrorCode::invalid_argument,"Document media is unavailable");
            };
            candidate->formatVersion={CurrentFormatMajor,CurrentFormatMinor};
        }
        auto unique=[&](std::string_view prefix,auto exists) {
            for (std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
                auto value=std::string(prefix)+std::to_string(number);
                if (!exists(value)) return value;
            }
            throw std::overflow_error("Document identity is exhausted");
        };
        const auto layer=unique("layer.generated.",[&](const auto &id){return findLayer(*candidate,id) || findAudioTrack(*candidate,id);});
        const auto asset=unique("asset.generated.",[&](const auto &id){return findAsset(*candidate,id) || findAudioAsset(*candidate,id);});
        DocumentEditor editor(*candidate);
        if (end>candidate->timeline.frameCount) {
            const auto extended=editor.setFrameCount(end);
            if (!extended.ok()) return ii::core::fail(ErrorCode::invalid_argument,extended.message);
        }
        video.id=asset;
        const auto inserted=editor.insertVideoAsset(std::move(video));
        if (!inserted.ok()) return ii::core::fail(ErrorCode::invalid_argument,inserted.message);
        LayerProperties properties;properties.id=layer;properties.name=name.empty()?"Generated video":std::move(name);
        properties.artboardId=std::string(artboard);properties.frameRange=LayerFrameRange{start,static_cast<FrameIndex>(end-1)};
        const auto added=editor.insertLayer(VideoLayer{std::move(properties),StaticSource{asset},{}},candidate->layers.size());
        if (!added.ok()) return ii::core::fail(ErrorCode::invalid_argument,added.message);
        for (auto &sound:audio) {
            const auto audioId=unique("audio.generated.",[&](const auto &id){return findAsset(*candidate,id) || findAudioAsset(*candidate,id);});
            const auto trackId=unique("track.generated.",[&](const auto &id){return findLayer(*candidate,id) || findAudioTrack(*candidate,id);});
            const auto clipId=unique("clip.generated.",[&](const auto &id){return std::ranges::any_of(candidate->audioTracks,
                [&](const auto &track){return findAudioClip(track,id)!=nullptr;});});
            const auto required=audioSampleFrameCount(low,docRate,sound.sampleRate);
            if (!required || !*required || !sound.encoded)
                return ii::core::fail(ErrorCode::unsupported,"Generated audio cannot be aligned to this timeline");
            sound.id=audioId;sound.encoded->sampleFrames=*required;
            if (sound.encoded->leadingSilence>*required) sound.encoded->leadingSilence=*required;
            candidate->audioAssets.push_back(std::move(sound));
            candidate->audioTracks.push_back(AudioTrackLayer{trackId,"Generated audio",false,0,
                {AudioClip{clipId,"Generated audio",audioId,start,low,0,0,true}}});
        }
        const auto verified=validate(*candidate);
        if (!verified.ok()) return ii::core::fail(ErrorCode::invalid_argument,verified.issues.front().message);
        auto rows=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),layers.get());
        const auto count=candidate->timeline.frameCount;
        document_=std::move(candidate);media_=std::move(combined);(void)layers.set(std::move(rows));
        if (documentGeneration.get()!=generation) return ii::core::fail(ErrorCode::cancelled,"The active document changed while applying the result");
        (void)frameCount.set(count);
        if (documentGeneration.get()!=generation) return ii::core::fail(ErrorCode::cancelled,"The active document changed while applying the result");
        if (auto edited=changed(generation);!edited) return std::unexpected(edited.error());
        return layer;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot apply the generated video",std::current_exception());}
}
ii::core::Result<std::string> DocumentSession::createAudioTrack() {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return std::unexpected(valid.error());
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_) return ii::core::fail(ErrorCode::busy,"Another canvas operation is in progress");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        auto unique=[&](std::string_view prefix,auto exists) {
            for (std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
                auto value=std::string(prefix)+std::to_string(number);
                if (!exists(value)) return value;
            }
            throw std::overflow_error("Document identity is exhausted");
        };
        const auto id=unique("audio.track.",[&](const auto &value) {
            return findLayer(*document_,value) || findAudioTrack(*document_,value);
        });
        const auto name=unique("Audio ",[&](const auto &value) {
            return std::ranges::any_of(document_->audioTracks,[&](const auto &track){return track.name==value;}) ||
                   std::ranges::any_of(document_->layers,[&](const auto &layer){return layerProperties(layer).name==value;});
        });
        const auto generation=documentGeneration.get();
        if (auto detached=detachForEdit(false); !detached) return std::unexpected(detached.error());
        auto *edited=document_.get();const auto priorVersion=edited->formatVersion;
        try {
            DocumentEditor editor(*edited);
            const auto inserted=editor.insertAudioTrack(AudioTrackLayer{.id=id,.name=name});
            if (!inserted.ok()) return ii::core::fail(ErrorCode::invalid_argument,inserted.message);
        } catch (...) {
            // The ID was unused before this operation. Retire a partial insert
            // if validation or allocation threw inside the editor.
            const auto found=std::ranges::find_if(edited->audioTracks,[&](const auto &track){return track.id==id;});
            if (found!=edited->audioTracks.end()) edited->audioTracks.erase(found);
            edited->formatVersion=priorVersion;
            throw;
        }
        if (auto changedResult=changed(generation,false); !changedResult) return std::unexpected(changedResult.error());
        return id;
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot create the audio track",std::current_exception());
    }
}
ii::core::Result<std::string> DocumentSession::duplicateLayer(std::string_view requested) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return std::unexpected(valid.error());
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another layer operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    if (visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Canvas visual revision is exhausted");
    const std::string sourceId(requested);
    const auto *source=findLayer(*document_,sourceId);
    if (!source || !detail::layerInScope(*document_,selectedArtboard.get(),*source))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    if (!layerKind(*source))
        return ii::core::fail(ErrorCode::invalid_argument,"Only bitmap and vector layers can be duplicated");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        const auto priorSelection=selectedLayer.get();
        auto candidate=std::make_shared<Document>(*document_);
        const auto *original=findLayer(*candidate,sourceId);
        const auto position=static_cast<std::size_t>(original-candidate->layers.data());
        auto copy=*original;
        auto unique=[&](std::string_view prefix,auto exists) {
            for (std::uint64_t number=1;number<std::numeric_limits<std::uint64_t>::max();++number) {
                auto value=std::string(prefix)+std::to_string(number);
                if (!exists(value)) return value;
            }
            throw std::overflow_error("Document identity is exhausted");
        };
        const auto newId=unique("layer.copy.",[&](const auto &value) {
            return findLayer(*candidate,value) || std::ranges::any_of(candidate->audioTracks,[&](const auto &track){return track.id==value;});
        });
        layerProperties(copy).id=newId;
        layerProperties(copy).name+=" copy";
        std::map<std::string,std::string> copies;
        auto cloneAsset=[&](const std::string &oldId) -> std::string {
            if (auto found=copies.find(oldId);found!=copies.end()) return found->second;
            const auto *asset=findAsset(*candidate,oldId);
            if (!asset) throw std::runtime_error("Layer source asset is unavailable");
            auto duplicate=*asset;
            auto id=unique("asset.copy.",[&](const auto &value) {
                return findAsset(*candidate,value) || std::ranges::any_of(candidate->audioAssets,[&](const auto &item){return item.id==value;});
            });
            std::visit([&](auto &item){item.id=id;},duplicate);
            candidate->assets.push_back(std::move(duplicate));
            copies.emplace(oldId,id);
            return id;
        };
        auto &appearance=layerProperties(copy).appearance;
        auto copyMask=[&](std::optional<LayerMask> &mask) {if (mask) mask->assetId=cloneAsset(mask->assetId);};
        copyMask(appearance.rasterMask); copyMask(appearance.vectorMask); copyMask(appearance.filterMask);
        for (auto &entry:appearance.maskStack) entry.mask.assetId=cloneAsset(entry.mask.assetId);
        std::vector<KeyframePlacement> keys;
        if (auto *content=staticLayerSource(copy)) content->assetId=cloneAsset(content->assetId);
        else if (keyframedLayerSource(copy)) {
            for (const auto &frame:candidate->frames)
                for (const auto &key:frame.keyframes)
                    if (key.layerId==sourceId) keys.push_back({frame.index,cloneAsset(key.assetId)});
        } else return ii::core::fail(ErrorCode::invalid_argument,"Unsupported layer source");
        DocumentEditor editor(*candidate);
        const auto result=keyframedLayerSource(copy)
            ?editor.insertKeyframedLayer(std::move(copy),std::move(keys),position+1)
            :editor.insertLayer(std::move(copy),position+1);
        if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
        auto rows=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),layers.get());
        document_=std::move(candidate);
        (void)layers.set(std::move(rows));
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during duplication");
        if (auto updated=changed(generation);!updated) return std::unexpected(updated.error());
        if (priorSelection==sourceId && selectedLayer.get()==sourceId) {
            if (auto selected=selectLayer(newId); !selected) return std::unexpected(selected.error());
        }
        return newId;
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot duplicate the selected layer",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::moveLayer(std::string_view requested,std::size_t destination) {
    using namespace iiSharedCanvas;
    if (auto valid=editable();!valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another layer operation is in progress");
    const auto rows=layers.get();const auto found=std::ranges::find_if(rows,[&](const auto &row){return row->id==requested;});
    if (found==rows.end() || destination>=rows.size())
        return ii::core::fail(ErrorCode::invalid_argument,"Layer or destination is unavailable");
    if (std::size_t(std::distance(rows.begin(),found))==destination) return {};
    const auto *target=findLayer(*document_,rows[destination]->id);
    if (!target || !detail::layerInScope(*document_,selectedArtboard.get(),requested))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is outside the selected artboard");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() || visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    try {
        ArtboardSelectionGuard guard(selectingArtboard_);const auto generation=documentGeneration.get();
        const auto index=std::size_t(target-document_->layers.data());
        auto candidate=std::make_shared<Document>(*document_);DocumentEditor editor(*candidate);
        const auto edited=editor.moveLayer(std::string(requested),index);
        if (!edited.ok()) return ii::core::fail(ErrorCode::invalid_argument,edited.message);
        auto projected=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),rows);
        document_=std::move(candidate);(void)layers.set(std::move(projected));
        if (generation!=documentGeneration.get()) return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer editing");
        return changed(generation);
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot reorder the layer",std::current_exception());}
}
ii::core::Result<void> DocumentSession::removeLayer(std::string_view requested) {
    using namespace iiSharedCanvas;
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (editingStructure_ || selectingArtboard_) return ii::core::fail(ErrorCode::busy,"Another layer operation is in progress");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max() ||
        visualRevision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    const std::string id(requested);
    const auto *existing=findLayer(*document_,id);
    if (!existing || !detail::layerInScope(*document_,selectedArtboard.get(),*existing))
        return ii::core::fail(ErrorCode::invalid_argument,"Layer is unavailable");
    struct Guard {bool &flag; explicit Guard(bool &value):flag(value){flag=true;} ~Guard(){flag=false;}} guard(editingStructure_);
    try {
        const auto generation=documentGeneration.get();
        const auto &currentRows=layers.get();
        const auto row=std::ranges::find_if(currentRows,[&](const auto &item){return item->id==id;});
        if (row==currentRows.end()) return ii::core::fail(ErrorCode::failed,"Layer projection is out of date");
        const auto index=static_cast<std::size_t>(row-currentRows.begin());
        auto candidate=std::make_shared<Document>(*document_);
        DocumentEditor editor(*candidate);
        const auto result=editor.removeLayer(id);
        if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
        auto rows=detail::projectLayers(*candidate,selectedArtboard.get(),shared_from_this(),currentRows);
        const auto fallback=rows.empty()?std::string{}:rows[std::min(index,rows.size()-1)]->id;
        document_=std::move(candidate);
        (void)layers.set(std::move(rows));
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer removal");
        if (selectedLayer.get()==id) {
            if (fallback.empty()) {selectedLayerGeneration_=0;(void)selectedLayer.set({});}
            else if (auto selected=selectLayer(fallback); !selected) return selected;
        }
        if (documentGeneration.get()!=generation)
            return ii::core::fail(ErrorCode::cancelled,"The active document changed during layer removal");
        return changed(generation);
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot remove the selected layer",std::current_exception());
    }
}
ii::core::Result<void> DocumentSession::editPublication(std::string_view key,std::string value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (key!="title" && key!="description") return ii::core::fail(ErrorCode::invalid_argument,"Unknown publication field");
    auto metadata=document_->publicationMetadata.value_or(iiSharedCanvas::PublicationMetadata{});
    if (document_->publicationMetadata && (key=="title"?metadata.title:metadata.description)==value) return {};
    const auto generation=documentGeneration.get();
    if (key=="title") metadata.title=std::move(value); else metadata.description=std::move(value);
    if (auto result=detachForEdit(false); !result) return result;
    iiSharedCanvas::DocumentEditor editor(*document_);
    const auto result=editor.setPublicationMetadata(std::move(metadata));
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    if (result.changed) {
        const auto title=document_->publicationMetadata->title,description=document_->publicationMetadata->description;
        (void)publicationTitle.set(title);
        if (documentGeneration.get()!=generation) return ii::core::fail(ErrorCode::cancelled,"The active document changed during editing");
        (void)publicationDescription.set(description);
        return changed(generation,false);
    }
    return {};
}
ii::core::Result<void> DocumentSession::editPublicationSetting(std::string key,iiSharedCanvas::PublicationSetting value) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (key.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Publication setting requires a key");
    auto metadata=document_->publicationMetadata.value_or(iiSharedCanvas::PublicationMetadata{});
    const auto found=metadata.settings.find(key);
    if (found!=metadata.settings.end() && found->second==value) return {};
    metadata.settings[std::move(key)]=std::move(value);
    const auto generation=documentGeneration.get();
    if (auto result=detachForEdit(false); !result) return result;
    iiSharedCanvas::DocumentEditor editor(*document_);
    const auto result=editor.setPublicationMetadata(std::move(metadata));
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    return result.changed?changed(generation,false):ii::core::Result<void>{};
}
ii::core::Result<void> DocumentSession::removePublicationSetting(std::string_view key) {
    if (auto valid=editable(); !valid) return valid;
    if (!document_) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    if (key.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Publication setting requires a key");
    if (!document_->publicationMetadata || !document_->publicationMetadata->settings.contains(std::string(key))) return {};
    auto metadata=*document_->publicationMetadata;
    metadata.settings.erase(std::string(key));
    const auto generation=documentGeneration.get();
    if (auto result=detachForEdit(false); !result) return result;
    iiSharedCanvas::DocumentEditor editor(*document_);
    const auto result=editor.setPublicationMetadata(std::move(metadata));
    if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.message);
    return result.changed?changed(generation,false):ii::core::Result<void>{};
}
ii::core::Result<bool> DocumentSession::acknowledgeSave(std::uint64_t generation,std::uint64_t savedRevision,
    const iiSharedCanvas::Document &captured,iiSharedCanvas::Document confirmed,DocumentMediaRead media) {
    if (auto valid=writable(); !valid) return std::unexpected(valid.error());
    if (!document_ || documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The active document changed while saving");
    if (revision.get()==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Document revision is exhausted");
    try {
        if (revision.get()==savedRevision) {
            // The SDK may stamp authorship while committing. Preserve its
            // confirmed document without disturbing selection or playhead.
            document_=std::make_shared<iiSharedCanvas::Document>(std::move(confirmed));
            if (media) media_=std::move(media);
            acknowledgeHistorySave();
            const auto committedRevision=savedRevision+1;
            (void)revision.set(committedRevision);
            if (documentGeneration.get()!=generation)
                return ii::core::fail(ErrorCode::cancelled,"The active document changed while saving");
            if (revision.get()!=committedRevision) return false;
            (void)dirty.set(false);
            if (documentGeneration.get()!=generation)
                return ii::core::fail(ErrorCode::cancelled,"The active document changed while saving");
            return revision.get()==committedRevision && !dirty.get();
        }
        // Retain subsequent user edits. Bring forward only the SDK's committed
        // authorship when the user has not independently changed that field.
        // A captured snapshot can still be reached by undo after an in-flight
        // save. Keep its state id so returning to it is correctly marked clean.
        savedHistoryState_.reset();
        for (const auto &state:undo_) if (state.document.get()==&captured) {
            savedHistoryState_=state.id;break;
        }
        if (iiSharedCanvas::authorshipDump(document_->authorship)==iiSharedCanvas::authorshipDump(captured.authorship) &&
            iiSharedCanvas::authorshipDump(document_->authorship)!=iiSharedCanvas::authorshipDump(confirmed.authorship)) {
            if (auto result=detachForEdit(false); !result) return std::unexpected(result.error());
            document_->authorship=std::move(confirmed.authorship);
            historyBase_=document_;
            (void)revision.set(revision.get()+1);
        }
        return false;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot reconcile the saved canvas",std::current_exception());}
}
void DocumentLayerRow::select() {if (auto value=owner.lock()) (void)value->selectLayer(id);}
void DocumentLayerRow::toggleVisible(bool value) {if (auto model=owner.lock()) (void)model->setLayerVisible(id,value);}
}
