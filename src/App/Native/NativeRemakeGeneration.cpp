#include "NativeRemakeGeneration.h"
#include "NativeRemakeGeneration.generated.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dreamscapes::native {
RemakeGenerationModel::RemakeGenerationModel(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<generation::GenerationWorkspaceModel> draft,Submit submit,Review review,std::function<void()> close)
    :heading(draft && draft->video?"Local video generation":"Local image generation"),document_(std::move(document)),
     draft_(std::move(draft)),submit_(std::move(submit)),review_(std::move(review)),close_(std::move(close)) {
    if (!document_ || !draft_ || !submit_) throw std::invalid_argument("Generation panel requires a document, draft and submit service");
}
std::shared_ptr<RemakeGenerationModel> RemakeGenerationModel::create(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<generation::GenerationWorkspaceModel> draft,Submit submit,std::function<void()> review,std::function<void()> close) {
    Review withJob;
    if(review)withJob=[review=std::move(review)](generation::Queue::Job){review();};
    return createWithJob(std::move(document),std::move(draft),std::move(submit),std::move(withJob),std::move(close));
}
std::shared_ptr<RemakeGenerationModel> RemakeGenerationModel::createWithJob(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<generation::GenerationWorkspaceModel> draft,Submit submit,Review review,std::function<void()> close) {
    auto model=std::shared_ptr<RemakeGenerationModel>(new RemakeGenerationModel(std::move(document),std::move(draft),
        std::move(submit),std::move(review),std::move(close)));
    model->start();return model;
}
void RemakeGenerationModel::start() {
    const std::weak_ptr<RemakeGenerationModel> weak=shared_from_this();
    artboardsObserver_=document_->artboards.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->updateTarget();});
    selectionObserver_=document_->selectedArtboard.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->updateTarget();});
    fieldsObserver_=draft_->fields.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->updateFields();});
    canGenerateObserver_=draft_->canGenerate.observe([weak](bool,std::uint64_t){if(auto self=weak.lock())self->updateTarget();});
    serviceObserver_=draft_->serviceStatus.observe([weak](const auto &value,std::uint64_t){
        if(auto self=weak.lock();self && !self->job_)(void)self->status.set(value);
    });
    updateFields();updateTarget();(void)status.set(draft_->serviceStatus.get());
}
void RemakeGenerationModel::updateFields() {
    std::vector<generation::GenerationWorkspaceModel::Field> shown;
    for(const auto &field:draft_->fields.get())
        if(field->key!="width" && field->key!="height") shown.push_back(field);
    (void)fields.set(std::move(shown));
}
void RemakeGenerationModel::updateTarget() {
    const auto id=document_->selectedArtboard.get();
    const auto &rows=document_->artboards.get();
    const auto found=std::ranges::find_if(rows,[&](const auto &row){return row.token==id;});
    const bool valid=found!=rows.end();
    (void)target.set(valid?found->name+" · "+found->dimensions:"Select an artboard");
    (void)canGenerate.set(valid && draft_->canGenerate.get());
}
ii::core::Result<void> RemakeGenerationModel::submit() {
    if(!canGenerate.get()) return ii::core::fail(ii::core::ErrorCode::unsupported,"Generation inputs or target are unavailable");
    const auto keepAlive=shared_from_this();
    const auto capturedTarget=target.get();
    auto result=submit_(draft_->parameters());
    if(!result){(void)status.set(result.error().message);return std::unexpected(result.error());}
    jobObserver_={};progressObserver_={};job_=*result;submittedTarget_=capturedTarget;
    const std::weak_ptr<RemakeGenerationModel> weak=shared_from_this();
    jobObserver_=job_->state.observe([weak](auto,std::uint64_t){if(auto self=weak.lock())self->updateJob();});
    progressObserver_=job_->progress.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->updateJob();});
    (void)canReview.set(bool(review_));updateJob();return {};
}
void RemakeGenerationModel::updateJob() {
    if(!job_)return;
    std::string state;
    switch(job_->state.get()) {
        case generation::QueueState::Queued:state="Queued";break;
        case generation::QueueState::Running:state="Generating";break;
        case generation::QueueState::Completed:state="Ready for review";break;
        case generation::QueueState::Failed:state=job_->error.get().empty()?"Generation failed":job_->error.get();break;
        case generation::QueueState::Canceled:state="Generation canceled";break;
    }
    (void)status.set(state+" · "+submittedTarget_);
}
void RemakeGenerationModel::openReview(){
    const auto keepAlive=shared_from_this();auto action=review_;
    if(action && canReview.get())action(job_);
}
void RemakeGenerationModel::close(){
    const auto keepAlive=shared_from_this();auto action=close_;
    if(action)action();
}
void RemakeGenerationModel::sizeChanged(double w,double h){
    const auto keepAlive=shared_from_this();
    if(std::isfinite(w) && std::isfinite(h) && w>=0 && h>=0){(void)width.set(w);(void)height.set(h);}
}
ii::core::Result<void> buildRemakeGeneration(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
    std::shared_ptr<RemakeGenerationModel> model) {
    if(!model)return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Generation panel requires a model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeGenerationBackend>([model]{return NativeRemakeGenerationBackend(model);});
    return lvui_generated::NativeRemakeGeneration::build(builder,parent,[](auto &){},nullptr,factories);
}
}
