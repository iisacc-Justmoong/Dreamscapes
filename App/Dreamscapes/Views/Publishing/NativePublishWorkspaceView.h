#pragma once
#include "NativePublishWorkspace.h"
#include <iiGUI>

namespace dreamscapes::publishing {
[[nodiscard]] ii::core::Result<void> buildWorkspace(ii::gui::WidgetBuilder &,ii::gui::Widget,std::shared_ptr<WorkspaceModel>);
}
class NativePublishWorkspaceBackend final {
  public:
    explicit NativePublishWorkspaceBackend(std::shared_ptr<dreamscapes::publishing::WorkspaceModel> value)
        : model(std::move(value)),document(model->document()),targets(model->targets),reviewFields(model->reviewFields),plannedPostViews(model->plannedPostViews),platformName(model->platformName),
          policyText(model->policyText),planText(model->planText),renderStatus(model->renderStatus),draftMessage(model->draftMessage),publicationStatus(model->publicationStatus),manualStatus(model->manualStatus),openPlatformText(model->openPlatformText),
          bufferStatus(model->bufferStatus),canPublishToBuffer(model->canPublishToBuffer),
          canPublish(model->canPublish),canThread(model->canThread),hasFrame(model->hasFrame),canSaveDraft(model->canSaveDraft),reviewOpen(model->reviewOpen),canExportManual(model->canExportManual),canOpenPlatform(model->canOpenPlatform),canCopyCaption(model->canCopyCaption),renderedFrame(model->renderedFrame),
          threaded(model->threaded),width(model->width),height(model->height),contentWidth(model->contentWidth),panelWidth(model->panelWidth),
          previewWidth(model->previewWidth),previewHeight(model->previewHeight),listWidth(model->listWidth),listHeight(model->listHeight),
          railWidth(model->railWidth),editorWidth(model->editorWidth),detailWidth(model->detailWidth),showDetail(model->showDetail),stage(model->stage),previewIssues(model->previewIssues),
          hasDocument(document->hasDocument),title(document->publicationTitle),description(document->publicationDescription) {}
    std::function<void(double,double)> sizeHandler(double);
    void editTitle(std::string value) {(void)model->editTitle(std::move(value));}
    void editDescription(std::string value) {(void)model->editDescription(std::move(value));}
    void setThreaded(bool value) {(void)model->setThreaded(value);}
    void saveDraft() {(void)model->saveDraft();}
    void publish() {(void)model->publish();}
    void publishToBuffer() {(void)model->publishToBuffer();}
    void exportManualMedia() {(void)model->exportManualMedia();}
    void openManualPlatform() {(void)model->openManualPlatform();}
    void copyManualCaption() {(void)model->copyManualCaption();}
    void closeReview() {model->closeReview();}
    void showSource() {(void)model->setStage(0);}
    void showTargets() {(void)model->setStage(1);}
    void showOptions() {(void)model->setStage(2);}
    void showReview() {(void)model->setStage(3);}
    void manageAccounts() {(void)model->manageAccounts();}
    void previewSizeChanged(double width,double height) {model->previewSizeChanged(width,height);}
    void listSizeChanged(double width,double height) {model->listSizeChanged(width,height);}
    std::shared_ptr<dreamscapes::publishing::WorkspaceModel> model;
    ii::core::Observable<std::string> &bufferStatus;
    ii::core::Observable<bool> &canPublishToBuffer;
    std::shared_ptr<dreamscapes::native::DocumentSession> document;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::publishing::Target>>> &targets;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::publishing::ReviewField>>> &reviewFields;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::publishing::PlannedPostView>>> &plannedPostViews;
    ii::core::Observable<std::string> &platformName,&policyText,&planText,&renderStatus,&draftMessage,&publicationStatus,&manualStatus,&openPlatformText;
    ii::core::Observable<bool> &canPublish,&canThread,&hasFrame,&canSaveDraft,&reviewOpen,&canExportManual,&canOpenPlatform,&canCopyCaption;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> &renderedFrame;
    ii::core::Observable<bool> &threaded;
    ii::core::Observable<double> &width,&height,&contentWidth,&panelWidth,&previewWidth,&previewHeight,&listWidth,&listHeight;
    ii::core::Observable<double> &railWidth,&editorWidth,&detailWidth;
    ii::core::Observable<bool> &showDetail;
    ii::core::Observable<int> &stage;
    ii::core::Observable<std::string> &previewIssues;
    ii::core::Observable<bool> &hasDocument;
    ii::core::Observable<std::string> &title,&description;
};
