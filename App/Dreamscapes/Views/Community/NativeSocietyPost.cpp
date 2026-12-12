#include "NativeSocietyPost.h"
#include "NativeSocietyPost.generated.h"
#include "Dreamscapes/Views/Editor/NativeEditorFrame.h"
#include <LVUI>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace dreamscapes::community {
WorkspaceModel::WorkspaceModel(std::shared_ptr<native::DocumentSession> document) : document_(std::move(document)) {}
std::shared_ptr<WorkspaceModel> WorkspaceModel::create(std::shared_ptr<native::DocumentSession> document) {
    if (!document) throw std::invalid_argument("Society draft requires a document session");
    auto model=std::shared_ptr<WorkspaceModel>(new WorkspaceModel(std::move(document)));
    model->start();return model;
}
void WorkspaceModel::start() {
    const std::weak_ptr<WorkspaceModel> weak=shared_from_this();
    readOnlyObserver_=document_->readOnly.observe([weak](bool,std::uint64_t) {
        if (auto self=weak.lock()) self->updateSaveAvailability();
    });
    documentObserver_=document_->hasDocument.observe([weak](bool,std::uint64_t) {
        if (auto self=weak.lock()) self->updateSaveAvailability();
    });
    updateSaveAvailability();
}
void WorkspaceModel::updateSaveAvailability() {
    (void)canSaveDraft.set(document_->hasDocument.get() && !document_->readOnly.get() && draftSaveAvailable_ && bool(saveDraft_));
}
ii::core::Result<void> WorkspaceModel::editTitle(std::string value) {return document_->editPublication("title",std::move(value));}
ii::core::Result<void> WorkspaceModel::editDescription(std::string value) {return document_->editPublication("description",std::move(value));}
void WorkspaceModel::setDraftSaveHandler(std::function<ii::core::Result<void>()> value) {
    saveDraft_=std::move(value);updateSaveAvailability();
}
void WorkspaceModel::setDraftSaveAvailable(bool value) {draftSaveAvailable_=value;updateSaveAvailability();}
void WorkspaceModel::setDraftMessage(std::string value) {(void)draftMessage.set(std::move(value));}
ii::core::Result<void> WorkspaceModel::saveDraft() {
    auto handler=saveDraft_;
    if (!canSaveDraft.get() || !handler) return ii::core::fail(ii::core::ErrorCode::unsupported,"Draft save is unavailable");
    auto result=handler();if (!result) (void)draftMessage.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::publish() {
    return ii::core::fail(ii::core::ErrorCode::unsupported,communityStatus.get());
}
void WorkspaceModel::setFramePresenter(std::shared_ptr<editor::FramePresenter> presenter) {
    imageObserver_={};statusObserver_={};
    if (framePresenter_) (void)framePresenter_->setVisible(false);
    framePresenter_=std::move(presenter);
    if (!framePresenter_) {
        (void)renderedFrame.set({});(void)hasFrame.set(false);(void)renderStatus.set("Canvas renderer unavailable");return;
    }
    const std::weak_ptr<WorkspaceModel> weak=shared_from_this();
    imageObserver_=framePresenter_->image.observe([weak](const auto &image,std::uint64_t) {
        if (auto self=weak.lock()) {(void)self->renderedFrame.set(image);(void)self->hasFrame.set(bool(image));}
    },true);
    statusObserver_=framePresenter_->status.observe([weak](const auto &message,std::uint64_t) {
        if (auto self=weak.lock()) (void)self->renderStatus.set(message);
    },true);
    (void)framePresenter_->setViewport(previewWidth.get(),previewHeight.get());
    (void)framePresenter_->setVisible(visible_);
}
void WorkspaceModel::setVisible(bool value) {visible_=value;if (framePresenter_) (void)framePresenter_->setVisible(value);}
void WorkspaceModel::sizeChanged(double w,double h,double maximumPanel) {
    if (!std::isfinite(w)||!std::isfinite(h)||!std::isfinite(maximumPanel)||w<0||h<0||w>8192||h>8192||maximumPanel<=0) return;
    (void)width.set(w);(void)height.set(h);
    const auto panel=std::min(maximumPanel,w/3.0);
    (void)panelWidth.set(std::max(1.0,panel));(void)contentWidth.set(std::max(1.0,w-panel));
}
void WorkspaceModel::previewSizeChanged(double w,double h) {
    if (!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0||w>8192||h>8192) return;
    (void)previewWidth.set(w);(void)previewHeight.set(h);
    if (framePresenter_) (void)framePresenter_->setViewport(w,h);
}
ii::core::Result<void> buildWorkspace(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,std::shared_ptr<WorkspaceModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Society draft view requires its model");
    auto factories=lvui::native::BackendFactories{}.with<NativeSocietyPostBackend>([model]{return NativeSocietyPostBackend(model);});
    return lvui_generated::NativeSocietyPost::build(builder,parent,[](auto &) {},nullptr,factories);
}
}
std::function<void(double,double)> NativeSocietyPostBackend::sizeHandler(double maximumPanel) {
    const std::weak_ptr<dreamscapes::community::WorkspaceModel> weak=model;
    return [weak,maximumPanel](double w,double h) {if (auto value=weak.lock()) value->sizeChanged(w,h,maximumPanel);};
}
