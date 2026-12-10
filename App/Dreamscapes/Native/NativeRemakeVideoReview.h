#pragma once

#include "NativeCanvasFileModel.h"
#include "Dreamscapes/Generation/NativeGenerationQueue.h"
#include "Dreamscapes/Views/Result/NativeReviewMedia.h"
#include <iiGUI>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dreamscapes::native {
// Window-owned review of one immutable generation request. The queue, file
// worker and document are injected and remain owner-thread confined. No file
// is opened or document modified until the user explicitly applies a result.
class RemakeVideoReviewModel final : public std::enable_shared_from_this<RemakeVideoReviewModel> {
  public:
    using Apply=std::function<ii::core::Result<void>(const vm::Value &)>;
    static std::shared_ptr<RemakeVideoReviewModel> create(std::shared_ptr<DocumentSession>,
        std::shared_ptr<generation::Queue>,generation::Queue::Job,std::shared_ptr<CanvasFileModel>,Apply,std::function<void()>,
        bool videoImportAvailable,std::shared_ptr<review::ReviewPlaybackPort> playback={});
    // Selects an output from this job; an invalid index leaves state intact.
    [[nodiscard]] ii::core::Result<void> selectResult(int);
    // Starts decoding only for a finished job and its still-open target document.
    [[nodiscard]] ii::core::Result<void> apply();
    // Discard closes the presentation without deleting the output or history.
    void discard();
    void sizeChanged(double,double);
    ii::core::Observable<std::string> title,target,duration,result,status;
    ii::core::Observable<std::vector<std::string>> resultNames;
    ii::core::Observable<int> resultIndex{0};
    ii::core::Observable<bool> canApply{false},multiple{false};
    ii::core::Observable<double> width{1},height{1};
    std::shared_ptr<review::ReviewMediaModel> media;
    std::shared_ptr<ii::gui::NativeViewSource> mediaView;
  private:
    RemakeVideoReviewModel(std::shared_ptr<DocumentSession>,std::shared_ptr<generation::Queue>,
        generation::Queue::Job,std::shared_ptr<CanvasFileModel>,Apply,std::function<void()>,bool,
        std::shared_ptr<review::ReviewPlaybackPort>);
    void start();
    // Reprojects the captured request and queue outputs on the owner thread.
    void refresh();
    std::shared_ptr<DocumentSession> document_;
    std::shared_ptr<generation::Queue> queue_;
    generation::Queue::Job job_;
    std::shared_ptr<CanvasFileModel> files_;
    Apply apply_;
    std::function<void()> close_;
    std::vector<vm::Value> entries_;
    std::string actionStatus_;
    bool importAvailable_=false,pending_=false;
    ii::core::ObservableSubscription outputsObserver_,jobObserver_,boardsObserver_,generationObserver_,titleObserver_,busyObserver_;
};
[[nodiscard]] ii::core::Result<void> buildRemakeVideoReview(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                           std::shared_ptr<RemakeVideoReviewModel>);
}

// The generated LVUI scope retains the presentation model while mounted.
class NativeRemakeVideoReviewBackend final {
  public:
    explicit NativeRemakeVideoReviewBackend(std::shared_ptr<dreamscapes::native::RemakeVideoReviewModel> value)
        :model(std::move(value)),title(model->title),target(model->target),duration(model->duration),result(model->result),
         status(model->status),resultNames(model->resultNames),resultIndex(model->resultIndex),canApply(model->canApply),
         multiple(model->multiple),width(model->width),height(model->height),mediaView(model->mediaView),hasMedia(bool(mediaView)) {}
    void sizeChanged(double w,double h){model->sizeChanged(w,h);}
    void selectResult(int index){(void)model->selectResult(index);}
    void apply(){(void)model->apply();}
    void discard(){model->discard();}
    std::shared_ptr<dreamscapes::native::RemakeVideoReviewModel> model;
    ii::core::Observable<std::string> &title,&target,&duration,&result,&status;
    ii::core::Observable<std::vector<std::string>> &resultNames;
    ii::core::Observable<int> &resultIndex;
    ii::core::Observable<bool> &canApply,&multiple;
    ii::core::Observable<double> &width,&height;
    std::shared_ptr<ii::gui::NativeViewSource> mediaView;
    bool hasMedia;
};
