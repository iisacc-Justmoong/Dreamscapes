#pragma once
#include "NativePreferencesWorkspace.h"
#include <iiGUI>

namespace dreamscapes::preferences {
[[nodiscard]] ii::core::Result<void> buildWorkspace(ii::gui::WidgetBuilder &,ii::gui::Widget,std::shared_ptr<WorkspaceModel>);
}
class NativePreferencesWorkspaceBackend final {
  public:
    explicit NativePreferencesWorkspaceBackend(std::shared_ptr<dreamscapes::preferences::WorkspaceModel> value)
        : model(std::move(value)),categories(model->categories),fields(model->fields),integrations(model->integrations),manualIntegrations(model->manualIntegrations),category(model->category),
          status(model->status),accountGuidance(model->accountGuidance),integrationSetup(model->integrationSetup),integrationServer(model->integrationServer),
          integrationCode(model->integrationCode),integrationSetupStatus(model->integrationSetupStatus),integrationVerificationStatus(model->integrationVerificationStatus),integrationBusy(model->integrationBusy),
          integrationClientId(model->integrationClientId),integrationClientSecret(model->integrationClientSecret),integrationRedirect(model->integrationRedirect),
          integrationActionText(model->integrationActionText),integrationBoards(model->integrationBoards),integrationBoardIndex(model->integrationBoardIndex),integrationHasBoards(model->integrationHasBoards),
          integrationDeviceCallback(model->integrationDeviceCallback),
          integrationMastodonManual(model->integrationMastodonManual),
          bufferOrganizations(model->bufferOrganizations),bufferChannels(model->bufferChannels),bufferDeliveryOptions(model->bufferDeliveryOptions),
          bufferOrganizationIndex(model->bufferOrganizationIndex),bufferChannelIndex(model->bufferChannelIndex),bufferDeliveryIndex(model->bufferDeliveryIndex),
          bufferStatus(model->bufferStatus),bufferBusy(model->bufferBusy),
          integrationGuideTitle(model->integrationGuideTitle),integrationGuideText(model->integrationGuideText),integrationGuideVisible(model->integrationGuideVisible),
          width(model->width),height(model->height),sidebarWidth(model->sidebarWidth),detailWidth(model->detailWidth),accountActionsAvailable(model->accountActionsAvailable) {}
    std::function<void(double,double)> sizeHandler(double);
    void editIntegrationServer(std::string value) {(void)integrationServer.set(std::move(value));}
    void editIntegrationCode(std::string value) {(void)integrationCode.set(std::move(value));}
    void editIntegrationClientId(std::string value) {(void)integrationClientId.set(std::move(value));}
    void editIntegrationClientSecret(std::string value) {(void)integrationClientSecret.set(std::move(value));}
    void editIntegrationRedirect(std::string value) {model->editIntegrationRedirect(std::move(value));}
    void chooseIntegrationBoard(int value) {(void)integrationBoardIndex.set(value);}
    void beginIntegrationSetup() {(void)model->beginIntegrationSetup();}
    void beginManualMastodonSetup() {(void)model->beginManualMastodonSetup();}
    void finishIntegrationSetup() {(void)model->finishIntegrationSetup();}
    void reloadIntegrationSetup() {(void)model->reloadIntegrationSetup();}
    void prepareIntegrationCallback() {(void)model->prepareIntegrationCallback();}
    void copyIntegrationCallback() {(void)model->copyIntegrationCallback();}
    void cancelIntegrationSetup() {model->cancelIntegrationSetup();}
    void openIntegrationGuide() {(void)model->openIntegrationGuide();}
    void openSocietyAccount() {(void)model->openSocietyAccount();}
    void openLicensePricing() {(void)model->openLicensePricing();}
    void showBufferSetup() {(void)model->showBufferSetup();}
    void beginBufferSetup() {(void)model->beginBufferSetup();}
    void finishBufferSetup() {(void)model->finishBufferSetup();}
    void refreshBufferOrganizations() {(void)model->refreshBufferOrganizations();}
    void chooseBufferOrganization(int value) {(void)model->chooseBufferOrganization(value);}
    void chooseBufferChannel(int value) {(void)model->chooseBufferChannel(value);}
    void acknowledgeBufferQueue() {(void)model->acknowledgeBufferQueue();}
    void disconnectBuffer() {(void)model->disconnectBuffer();}
    void chooseBufferDelivery(int value) {if (value>=0 && value<2) (void)bufferDeliveryIndex.set(value);}
    std::shared_ptr<dreamscapes::preferences::WorkspaceModel> model;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::preferences::Category>>> &categories;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::preferences::Field>>> &fields;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::preferences::IntegrationTarget>>> &integrations;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::preferences::IntegrationTarget>>> &manualIntegrations;
    ii::core::Observable<std::string> &category,&status,&accountGuidance;
    ii::core::Observable<std::string> &integrationSetup,&integrationServer,&integrationCode,&integrationSetupStatus,&integrationVerificationStatus;
    ii::core::Observable<bool> &integrationBusy;
    ii::core::Observable<std::string> &integrationClientId,&integrationClientSecret,&integrationRedirect,&integrationActionText;
    ii::core::Observable<std::vector<std::string>> &integrationBoards;
    ii::core::Observable<int> &integrationBoardIndex;
    ii::core::Observable<bool> &integrationHasBoards,&integrationDeviceCallback,&integrationMastodonManual;
    ii::core::Observable<std::vector<std::string>> &bufferOrganizations,&bufferChannels,&bufferDeliveryOptions;
    ii::core::Observable<int> &bufferOrganizationIndex,&bufferChannelIndex,&bufferDeliveryIndex;
    ii::core::Observable<std::string> &bufferStatus;
    ii::core::Observable<bool> &bufferBusy;
    ii::core::Observable<std::string> &integrationGuideTitle,&integrationGuideText;
    ii::core::Observable<bool> &integrationGuideVisible;
    ii::core::Observable<double> &width,&height,&sidebarWidth,&detailWidth;
    ii::core::Observable<bool> &accountActionsAvailable;
};
