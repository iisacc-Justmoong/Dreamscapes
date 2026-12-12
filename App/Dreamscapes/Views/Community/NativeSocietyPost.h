#pragma once

#include "Dreamscapes/Native/NativeDocumentSession.h"
#include <iiGUI>
#include <iiSDKCore>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace dreamscapes::editor {class FramePresenter;}
namespace dreamscapes::community {

// Window-scoped Society draft. The document owns the text and the host owns
// the renderer and save operation. No social credentials or network authority
// are held here. A Society publishing service does not yet exist, so the
// publish action remains unavailable until that service has a real contract.
class WorkspaceModel final : public std::enable_shared_from_this<WorkspaceModel> {
  public:
    static std::shared_ptr<WorkspaceModel> create(std::shared_ptr<native::DocumentSession>);
    // Edit the owning document on its UI executor. DocumentSession enforces
    // read-only access and retains the change in the document's undo history.
    [[nodiscard]] ii::core::Result<void> editTitle(std::string);
    [[nodiscard]] ii::core::Result<void> editDescription(std::string);
    // The host injects a window-lifetime save operation; this model neither
    // selects a path nor writes files itself.
    void setDraftSaveHandler(std::function<ii::core::Result<void>()>);
    void setDraftSaveAvailable(bool);
    void setDraftMessage(std::string);
    [[nodiscard]] ii::core::Result<void> saveDraft();
    // Fails without side effects until Society supplies a real publication API.
    [[nodiscard]] ii::core::Result<void> publish();
    // The presenter is externally owned and stopped when detached or hidden.
    void setFramePresenter(std::shared_ptr<editor::FramePresenter>);
    void setVisible(bool);
    void sizeChanged(double,double,double);
    void previewSizeChanged(double,double);
    [[nodiscard]] std::shared_ptr<native::DocumentSession> document() const {return document_;}

    ii::core::Observable<std::string> draftMessage,renderStatus{"Canvas renderer unavailable"},
        communityStatus{"Society Community is not connected yet."};
    ii::core::Observable<bool> canSaveDraft{false},canPublish{false},hasFrame{false};
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> renderedFrame;
    ii::core::Observable<double> width{1},height{1},contentWidth{1},panelWidth{1},previewWidth{1},previewHeight{1};
  private:
    explicit WorkspaceModel(std::shared_ptr<native::DocumentSession>);
    void start();
    void updateSaveAvailability();
    std::shared_ptr<native::DocumentSession> document_;
    std::shared_ptr<editor::FramePresenter> framePresenter_;
    std::function<ii::core::Result<void>()> saveDraft_;
    ii::core::ObservableSubscription readOnlyObserver_,documentObserver_,imageObserver_,statusObserver_;
    bool visible_=false,draftSaveAvailable_=false;
};
[[nodiscard]] ii::core::Result<void> buildWorkspace(ii::gui::WidgetBuilder &,ii::gui::Widget,std::shared_ptr<WorkspaceModel>);
}

// The generated LVUI scope retains the model for the mounted view.
class NativeSocietyPostBackend final {
  public:
    explicit NativeSocietyPostBackend(std::shared_ptr<dreamscapes::community::WorkspaceModel> value)
        :model(std::move(value)),document(model->document()),draftMessage(model->draftMessage),renderStatus(model->renderStatus),
         communityStatus(model->communityStatus),canSaveDraft(model->canSaveDraft),canPublish(model->canPublish),
         hasFrame(model->hasFrame),renderedFrame(model->renderedFrame),width(model->width),height(model->height),
         contentWidth(model->contentWidth),panelWidth(model->panelWidth),previewWidth(model->previewWidth),
         previewHeight(model->previewHeight),hasDocument(document->hasDocument),readOnly(document->readOnly),title(document->publicationTitle),
         description(document->publicationDescription) {}
    std::function<void(double,double)> sizeHandler(double);
    void previewSizeChanged(double w,double h) {model->previewSizeChanged(w,h);}
    void editTitle(std::string value) {(void)model->editTitle(std::move(value));}
    void editDescription(std::string value) {(void)model->editDescription(std::move(value));}
    void saveDraft() {(void)model->saveDraft();}
    void publish() {(void)model->publish();}
    std::shared_ptr<dreamscapes::community::WorkspaceModel> model;
    std::shared_ptr<dreamscapes::native::DocumentSession> document;
    ii::core::Observable<std::string> &draftMessage,&renderStatus,&communityStatus;
    ii::core::Observable<bool> &canSaveDraft,&canPublish,&hasFrame;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> &renderedFrame;
    ii::core::Observable<double> &width,&height,&contentWidth,&panelWidth,&previewWidth,&previewHeight;
    ii::core::Observable<bool> &hasDocument,&readOnly;
    ii::core::Observable<std::string> &title,&description;
};
