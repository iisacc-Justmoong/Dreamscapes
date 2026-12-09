#pragma once

#include "NativeDocumentSession.h"
#include "Dreamscapes/Generation/NativeGenerationQueue.h"
#include "Dreamscapes/Views/Generation/NativeGenerationWorkspace.h"
#include <iiGUI>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dreamscapes::native {
// A window-owned presentation model. The document and existing generation
// draft are borrowed through shared ownership; a submission receives a copy
// of the draft and its target is fixed by the injected application service.
class RemakeGenerationModel final : public std::enable_shared_from_this<RemakeGenerationModel> {
  public:
    using Submit=std::function<ii::core::Result<generation::Queue::Job>(vm::Value)>;
    using Review=std::function<void(generation::Queue::Job)>;
    // Attaches owner-thread observers to the supplied document and draft.
    // Their services, job execution and storage remain owned by the caller.
    static std::shared_ptr<RemakeGenerationModel> create(std::shared_ptr<DocumentSession>,
        std::shared_ptr<generation::GenerationWorkspaceModel>,Submit,std::function<void()> review,std::function<void()> close);
    // Passes the exact submitted job to a review flow that needs its captured
    // document identity. The no-argument overload preserves existing clients.
    static std::shared_ptr<RemakeGenerationModel> createWithJob(std::shared_ptr<DocumentSession>,
        std::shared_ptr<generation::GenerationWorkspaceModel>,Submit,Review review,std::function<void()> close);
    // Sends a copy of the validated draft; failure leaves the document intact.
    [[nodiscard]] ii::core::Result<void> submit();
    // These actions may synchronously retire the view, so the model retains
    // itself for the duration of each injected callback.
    void openReview();
    void close();
    // Ignore invalid dimensions rather than publishing invalid layout state.
    void sizeChanged(double,double);
    ii::core::Observable<std::vector<generation::GenerationWorkspaceModel::Field>> fields;
    ii::core::Observable<std::string> target,status;
    ii::core::Observable<bool> canGenerate{false},canReview{false};
    ii::core::Observable<double> width{1},height{1};
    const std::string heading;
  private:
    RemakeGenerationModel(std::shared_ptr<DocumentSession>,std::shared_ptr<generation::GenerationWorkspaceModel>,
        Submit,Review,std::function<void()>);
    // Subscriptions are window-scoped and callbacks hold weak references.
    void start();
    // Project the currently selected target without touching document data.
    void updateTarget();
    // Size follows the target board; the remaining inputs come from the draft.
    void updateFields();
    // Present the captured target and latest queue state without applying it.
    void updateJob();
    std::shared_ptr<DocumentSession> document_;
    std::shared_ptr<generation::GenerationWorkspaceModel> draft_;
    Submit submit_;
    Review review_;
    std::function<void()> close_;
    generation::Queue::Job job_;
    std::string submittedTarget_;
    ii::core::ObservableSubscription artboardsObserver_,selectionObserver_,fieldsObserver_,canGenerateObserver_,
        serviceObserver_,jobObserver_,progressObserver_;
};
[[nodiscard]] ii::core::Result<void> buildRemakeGeneration(ii::gui::WidgetBuilder &,ii::gui::Widget,
    std::shared_ptr<RemakeGenerationModel>);
}

// The generated LVUI scope retains the model while its widget tree is mounted.
class NativeRemakeGenerationBackend final {
  public:
    explicit NativeRemakeGenerationBackend(std::shared_ptr<dreamscapes::native::RemakeGenerationModel> value)
        :model(std::move(value)),fields(model->fields),target(model->target),status(model->status),
         canGenerate(model->canGenerate),canReview(model->canReview),width(model->width),height(model->height),heading(model->heading) {}
    void submit(){(void)model->submit();}
    void review(){model->openReview();}
    void close(){model->close();}
    void sizeChanged(double w,double h){model->sizeChanged(w,h);}
    std::shared_ptr<dreamscapes::native::RemakeGenerationModel> model;
    ii::core::Observable<std::vector<dreamscapes::generation::GenerationWorkspaceModel::Field>> &fields;
    ii::core::Observable<std::string> &target,&status;
    ii::core::Observable<bool> &canGenerate,&canReview;
    ii::core::Observable<double> &width,&height;
    std::string heading;
};
