#pragma once

#include "NativeDocumentMedia.h"
#include <Document/Document.h>
#include <Document/DocumentHistory.h>
#include <iiSDKCore>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace dreamscapes::editor {struct PreparedBackgroundFill;struct PreparedAudioEdit;struct PreparedLightAdjustment;struct PreparedBrushStroke;}
namespace dreamscapes::native {
class DocumentSession;
enum class LayerKeyKind {source,motion};
// Immutable presentation data for one document-owned artboard. Selection is
// session-local; the row neither owns nor mutates the underlying document.
struct DocumentArtboardRow final {
    std::string token,name,dimensions;
    bool selected=false;
    friend bool operator==(const DocumentArtboardRow &,const DocumentArtboardRow &)=default;
};
// Optional members are applied as one transaction; an empty patch is a no-op.
struct ArtboardPropertiesPatch final {
    std::optional<std::string> name;
    std::optional<iiSharedCanvas::CanvasRegion> region;
    std::optional<std::uint32_t> backgroundArgb;
    std::optional<bool> visible;
};
struct MaskPatch final {
    std::optional<bool> enabled,inverted;
    std::optional<double> density,featherRadius;
    std::optional<iiSharedCanvas::MaskCombineMode> combine;
};
struct DocumentLayerRow final {
    std::string id;
    ii::core::Observable<std::string> name;
    ii::core::Observable<bool> visible{true},selected{false};
    std::weak_ptr<DocumentSession> owner;
    void select();
    void toggleVisible(bool);
};

// Owns a detached in-memory IISC draft. View navigation never persists edits.
class DocumentSession final : public std::enable_shared_from_this<DocumentSession> {
  public:
    static std::shared_ptr<DocumentSession> create();
    [[nodiscard]] ii::core::Result<void> attach(iiSharedCanvas::Document,std::string name,bool isNew=false,
        DocumentMediaRead media={});
    // The window owns this access decision and changes it on the session's
    // owner thread. Read-only sessions still admit document opening, selection
    // and timeline seeking; edits and history changes return an error without
    // changing the existing draft, revision or its externally owned files.
    [[nodiscard]] ii::core::Result<void> setReadOnly(bool);
    // Revert or reapply one completed document edit on the owner thread.
    // The session retains bounded immutable snapshots; opening another
    // document clears both branches. No file is written by these methods.
    [[nodiscard]] ii::core::Result<void> undo();
    [[nodiscard]] ii::core::Result<void> redo();
    // Selects an existing artboard without changing document content or revision.
    [[nodiscard]] ii::core::Result<void> selectArtboard(std::string_view);
    // Inserts the caller-supplied artboard transactionally via iiSharedCanvas.
    [[nodiscard]] ii::core::Result<void> insertArtboard(iiSharedCanvas::Artboard);
    // Rename or reorder an existing board without changing layer ownership.
    // Invalid inputs and no-op edits leave the snapshot and revision unchanged.
    [[nodiscard]] ii::core::Result<void> renameArtboard(std::string_view,std::string);
    [[nodiscard]] ii::core::Result<void> moveArtboard(std::string_view,std::size_t destination);
    // Validate and publish property changes together without transforming or
    // deleting the board's existing local layers and assets.
    [[nodiscard]] ii::core::Result<void> setArtboardProperties(std::string_view,const ArtboardPropertiesPatch &);
    // An empty id clears the current selection without changing the document.
    [[nodiscard]] ii::core::Result<void> selectLayer(std::string_view);
    [[nodiscard]] ii::core::Result<void> seek(std::int64_t);
    [[nodiscard]] ii::core::Result<void> setLayerVisible(std::string_view,bool);
    [[nodiscard]] ii::core::Result<void> setLayerOpacity(std::string_view,double);
    [[nodiscard]] ii::core::Result<void> setLayerBlend(std::string_view,RasterBlendMode);
    [[nodiscard]] ii::core::Result<void> setLayerTransform(std::string_view,const AffineTransform &);
    // RGB is 0xRRGGBB; an absent alpha retains each path's existing alpha.
    [[nodiscard]] ii::core::Result<void> setVectorSolidFill(std::string_view,std::uint32_t rgb,std::optional<std::uint8_t> alpha={});
    [[nodiscard]] ii::core::Result<std::string> createLayerMask(std::string_view);
    // Adds a non-destructive vector mask from a closed world-space lasso.
    [[nodiscard]] ii::core::Result<std::string> createLassoMask(std::string_view,std::vector<iiSharedCanvas::Point>);
    [[nodiscard]] ii::core::Result<std::string> duplicateLayerMask(std::string_view,std::string_view);
    [[nodiscard]] ii::core::Result<void> removeLayerMask(std::string_view,std::string_view);
    [[nodiscard]] ii::core::Result<void> updateLayerMask(std::string_view,std::string_view,const MaskPatch &);
    [[nodiscard]] ii::core::Result<void> setLayerMaskStackEnabled(std::string_view,bool);
    [[nodiscard]] ii::core::Result<void> setLayerRange(std::string_view,std::int64_t first,std::int64_t end);
    [[nodiscard]] ii::core::Result<void> moveLayerRange(std::string_view,std::int64_t first,std::int64_t end);
    [[nodiscard]] ii::core::Result<void> moveLayerKey(std::string_view,LayerKeyKind,std::int64_t from,std::int64_t to);
    [[nodiscard]] std::string canvasTransformStatus() const;
    [[nodiscard]] ii::core::Result<void> resizeCanvasCentered(std::int32_t width,std::int32_t height);
    [[nodiscard]] ii::core::Result<void> mirrorCanvas(bool horizontal);
    [[nodiscard]] ii::core::Result<void> rotateCanvas(double degrees);
    [[nodiscard]] ii::core::Result<std::string> createLayer(iiSharedCanvas::LayerKind);
    // Commit decoded generation pixels only to the captured document and
    // artboard. Existing snapshots, the active selection and unrelated boards
    // remain intact; mismatched target dimensions are rejected transactionally.
    [[nodiscard]] ii::core::Result<std::string> insertGeneratedImage(std::uint64_t generation,std::string_view artboard,
        RasterLayer pixels,std::string name);
    // Commit a decoded constant-rate asset atomically on the captured board.
    // The existing timeline is extended to contain the entire result, and
    // concurrent edits to the same still-open document are preserved.
    [[nodiscard]] ii::core::Result<std::string> insertGeneratedVideo(std::uint64_t generation,std::string_view artboard,
        iiSharedCanvas::VideoAsset video,iiSharedCanvas::FrameIndex start,std::string name,
        std::vector<iiSharedCanvas::AudioAsset> audio={},DocumentMediaRead media={});
    // Inserts both the vector asset and its layer as one document revision.
    [[nodiscard]] ii::core::Result<std::string> insertVectorDrawing(std::string,std::vector<iiSharedCanvas::VectorPath>);
    [[nodiscard]] ii::core::Result<void> commitBackgroundFill(editor::PreparedBackgroundFill);
    [[nodiscard]] ii::core::Result<void> commitLightAdjustment(editor::PreparedLightAdjustment);
    [[nodiscard]] ii::core::Result<void> commitBrushStroke(editor::PreparedBrushStroke);
    [[nodiscard]] ii::core::Result<void> commitAudioEdit(editor::PreparedAudioEdit);
    [[nodiscard]] ii::core::Result<std::string> createAudioTrack();
    [[nodiscard]] ii::core::Result<std::string> duplicateLayer(std::string_view);
    // Destination is an index in the selected artboard's projected layer list,
    // not the full document. Other boards' relative layer order is preserved.
    [[nodiscard]] ii::core::Result<void> moveLayer(std::string_view,std::size_t destination);
    [[nodiscard]] ii::core::Result<void> removeLayer(std::string_view);
    [[nodiscard]] ii::core::Result<void> editPublication(std::string_view,std::string);
    [[nodiscard]] ii::core::Result<void> editPublicationSetting(std::string,iiSharedCanvas::PublicationSetting);
    [[nodiscard]] ii::core::Result<void> removePublicationSetting(std::string_view);
    // Reconciles an already committed file with the same document generation.
    // Returns false when later edits remain unsaved.
    [[nodiscard]] ii::core::Result<bool> acknowledgeSave(std::uint64_t generation,std::uint64_t revision,
        const iiSharedCanvas::Document &captured,iiSharedCanvas::Document confirmed,DocumentMediaRead media={});
    [[nodiscard]] const iiSharedCanvas::Document *document() const noexcept;
    [[nodiscard]] bool hasCurrentLayerSelection() const;
    // Immutable snapshots keep the exact prior document alive on workers.
    // Only the owner thread may acquire a new snapshot.
    [[nodiscard]] std::shared_ptr<const iiSharedCanvas::Document> snapshot() const;
    // The media handle belongs to the same captured document generation; its
    // immutable ranges can be retained by workers independently of the view.
    [[nodiscard]] DocumentMediaRead media() const {return media_;}
    ii::core::Observable<bool> hasDocument{false},dirty{false},readOnly{false};
    ii::core::Observable<bool> canUndo{false},canRedo{false};
    ii::core::Observable<std::string> historyStatus;
    ii::core::Observable<std::string> title,dimensions,selectedLayer,publicationTitle,publicationDescription;
    ii::core::Observable<std::string> selectedArtboard;
    ii::core::Observable<std::vector<DocumentArtboardRow>> artboards;
    ii::core::Observable<std::int64_t> frame{0},frameCount{0};
    ii::core::Observable<std::uint64_t> revision{0},visualRevision{0},documentGeneration{0};
    ii::core::Observable<std::vector<std::shared_ptr<DocumentLayerRow>>> layers;
  private:
    DocumentSession()=default;
    [[nodiscard]] ii::core::Result<void> writable() const;
    [[nodiscard]] ii::core::Result<void> editable() const;
    [[nodiscard]] ii::core::Result<void> detachForEdit(bool visual=true);
    [[nodiscard]] ii::core::Result<void> changed(std::uint64_t generation,bool visual=true);
    // Record only committed edits. The previous snapshot also forces
    // detachForEdit to preserve history when an editor mutates in place.
    void rememberEdit();
    [[nodiscard]] ii::core::Result<void> restoreHistory(bool redo);
    [[nodiscard]] ii::core::Result<void> projectHistoryState();
    void resetHistory(bool isNew);
    void acknowledgeHistorySave();
    [[nodiscard]] ii::core::Result<void> updateArtboard(std::string_view,std::optional<std::string>,std::optional<std::size_t>);
    const std::thread::id owner_=std::this_thread::get_id();
    std::shared_ptr<iiSharedCanvas::Document> document_;
    DocumentMediaRead media_;
    struct HistoryState final {
        std::shared_ptr<iiSharedCanvas::Document> document;
        std::size_t bytes=0;
        std::uint64_t id=0;
    };
    iiSharedCanvas::DocumentHistoryLimits historyLimits_{};
    std::shared_ptr<iiSharedCanvas::Document> historyBase_;
    std::vector<HistoryState> undo_,redo_;
    std::size_t historyBytes_=0;
    std::uint64_t historyState_=0,nextHistoryState_=0;
    std::optional<std::uint64_t> savedHistoryState_;
    std::uint64_t selectedLayerGeneration_=0;
    bool reconcilingSelection_=false,selectionPending_=false,editingStructure_=false;
    bool selectingArtboard_=false;
};
}
