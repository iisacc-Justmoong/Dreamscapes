#pragma once

#include "NativeReviewGalleryView.h"
#include "NativeReviewQueue.h"
#include "NativeReviewMedia.h"
#include "Dreamscapes/Views/Failure/NativeFailureDetails.h"
#include "Dreamscapes/Views/Home/NativeHomeComposerPanel.h"
#include <iiSDKCore>
#include <iiGUI>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace dreamscapes::review {
class GenerationReviewWorkspace;

// A thumbnail owns only its presentation identity. Its command is ignored
// after the workspace or the corresponding result has been retired.
struct ProgressThumbnail final {
    std::string token, key, placeholder;
    ii::core::Observable<std::string> source;
    ii::core::Observable<bool> hasImage{false};
    bool preview = false;
    ii::core::Observable<bool> selected{false};
    std::weak_ptr<GenerationReviewWorkspace> owner;
    void select();
};

// Immutable inspector rows are replaced as a group when the focused asset or
// its detached document information changes. They never own the source file.
struct ProgressDetail final {
    std::string key, label, value;
    bool section = false, multiline = false;
};

// The reader is injected by the application. It must perform I/O off the UI
// thread and deliver a detached value on the owner's thread. An empty value
// means that the optional linked document could not be read.
using ProgressDocumentReader = std::function<void(std::string,std::function<void(vm::Value)>)>;

class GenerationReviewWorkspace final : public std::enable_shared_from_this<GenerationReviewWorkspace> {
  public:
    using Source=std::shared_ptr<ii::gui::NativeViewSource>;
    static std::shared_ptr<GenerationReviewWorkspace> create(std::shared_ptr<Session>,std::shared_ptr<QueueModel>,
        std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>>,
        std::shared_ptr<failure::FailureDetailsModel>,GalleryConfigure,std::function<void()> back,
        std::shared_ptr<ReviewPlaybackPort> playback={},Source composer={},
        std::shared_ptr<home::HomeComposerPanelModel> composerModel={},ProgressDocumentReader reader={});
    ~GenerationReviewWorkspace();
    void sizeChanged(double,double,double queueSize,double inspectorSize,double minimumResults,double gap,double inset);
    void back();
    void selectThumbnail(const std::string &key,bool preview);
    void inspectFailure();
    void cancelRunning();
    void setCompactPanel(int);
    void toggleGallery();
    Source failureView,mediaView,composerView,galleryView;
    std::shared_ptr<failure::FailureDetailsModel> failure;
    std::shared_ptr<ReviewMediaModel> media;
    std::shared_ptr<ReviewGalleryModel> gallery;
    ii::core::Observable<double> width{1},height{1},queueWidth{1},queueContentWidth{1},galleryWidth{1},
        centerContentWidth{1},inspectorWidth{1},inspectorContentWidth{1},thumbnailHeight{1},composerHeight{0},bodyHeight{1},stageHeight{1};
    ii::core::Observable<bool> showQueue{false},showInspector{false},showCenter{true},compact{false},showComposer{false},showMedia{false},
        reviewingAll{false},hasResults{false},
        hasFailure{false},canCancel{false};
    ii::core::Observable<std::string> runningSummary,queuedSummary,completedSummary,resultCount,
        title,status,emptyStatus,footer,position,assetType,viewModeLabel{"Review all"};
    ii::core::Observable<std::vector<std::shared_ptr<ProgressThumbnail>>> thumbnails;
    ii::core::Observable<std::vector<std::shared_ptr<ProgressDetail>>> details;
  private:
    void start();
    void refresh();
    void rebindQueue();
    void updateHeights();
    void refreshDetails(const vm::Value &,const vm::Value &);
    void requestDocument(const vm::Value &,const std::string &);
    std::function<void()> back_;
    GalleryConfigure configure_;
    ProgressDocumentReader reader_;
    std::shared_ptr<Session> session_;
    std::shared_ptr<QueueModel> queue_;
    std::shared_ptr<ChangePort> observer_;
    std::shared_ptr<home::HomeComposerPanelModel> composerModel_;
    std::vector<ii::core::ObservableSubscription> observations_,jobObservations_;
    std::string documentKey_,documentPath_;
    vm::Value documentInfo_;
    std::uint64_t documentRequest_=0;
    std::uint64_t nextThumbnailToken_=0;
    std::unordered_map<std::string,std::string> thumbnailTokens_;
    double lastWidth_=0,lastHeight_=0,lastQueue_=0,lastInspector_=0,lastMinimum_=0,lastGap_=0,lastInset_=0;
    double headerHeight_=0,verticalGap_=0;
    int compactPanel_=0;
    bool previewSelected_=false,documentLoading_=false,refreshing_=false,pending_=false;
};

// Reads only an explicitly linked local .iisc. The injected worker and event
// loop own scheduling; neither the selected result nor the document is edited.
[[nodiscard]] ProgressDocumentReader makeProgressDocumentReader(ii::runtime::EventLoop::Sender,
    std::function<bool(std::function<void()>)> submit);
[[nodiscard]] ii::core::Result<void> buildGenerationReviewWorkspace(ii::gui::WidgetBuilder &,ii::gui::Widget,
    std::shared_ptr<GenerationReviewWorkspace>,
    std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> images={});
}

class NativeGenerationReviewWorkspaceBackend final {
  public:
    using Model=dreamscapes::review::GenerationReviewWorkspace;
    explicit NativeGenerationReviewWorkspaceBackend(std::shared_ptr<Model> value)
        :model(std::move(value)),width(model->width),height(model->height),queueWidth(model->queueWidth),
         queueContentWidth(model->queueContentWidth),galleryWidth(model->galleryWidth),centerContentWidth(model->centerContentWidth),
         inspectorWidth(model->inspectorWidth),inspectorContentWidth(model->inspectorContentWidth),thumbnailHeight(model->thumbnailHeight),
         composerHeight(model->composerHeight),bodyHeight(model->bodyHeight),stageHeight(model->stageHeight),showQueue(model->showQueue),showInspector(model->showInspector),
         showCenter(model->showCenter),compact(model->compact),
         showComposer(model->showComposer),showMedia(model->showMedia),reviewingAll(model->reviewingAll),hasResults(model->hasResults),
         hasFailure(model->hasFailure),canCancel(model->canCancel),
         failureOpen(model->failure->open),runningSummary(model->runningSummary),queuedSummary(model->queuedSummary),
         completedSummary(model->completedSummary),resultCount(model->resultCount),title(model->title),status(model->status),
         emptyStatus(model->emptyStatus),footer(model->footer),position(model->position),assetType(model->assetType),viewModeLabel(model->viewModeLabel),
         thumbnails(model->thumbnails),details(model->details),failureView(model->failureView),mediaView(model->mediaView),
         composerView(model->composerView),galleryView(model->galleryView) {}
    std::function<void(double,double)> sizeHandler(double,double,double,double,double);
    void back() {model->back();}
    void inspectFailure() {model->inspectFailure();}
    void cancelRunning() {model->cancelRunning();}
    void showResults() {model->setCompactPanel(1);}
    void showPreview() {model->setCompactPanel(0);}
    void showDetails() {model->setCompactPanel(2);}
    void toggleGallery() {model->toggleGallery();}
    std::shared_ptr<Model> model;
    ii::core::Observable<double> &width,&height,&queueWidth,&queueContentWidth,&galleryWidth,&centerContentWidth,
        &inspectorWidth,&inspectorContentWidth,&thumbnailHeight,&composerHeight,&bodyHeight,&stageHeight;
    ii::core::Observable<bool> &showQueue,&showInspector,&showCenter,&compact,&showComposer,&showMedia,&reviewingAll,&hasResults,&hasFailure,&canCancel,&failureOpen;
    ii::core::Observable<std::string> &runningSummary,&queuedSummary,&completedSummary,&resultCount,&title,&status,
        &emptyStatus,&footer,&position,&assetType,&viewModeLabel;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::review::ProgressThumbnail>>> &thumbnails;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::review::ProgressDetail>>> &details;
    Model::Source failureView,mediaView,composerView,galleryView;
};
