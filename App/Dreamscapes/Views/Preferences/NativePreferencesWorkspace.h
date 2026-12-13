#pragma once
#include <iiSDKCore>
#include <functional>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace dreamscapes::preferences {
struct CategorySpec {std::string id,label;};
struct FieldSpec {std::string id,label,value; bool writable=false,choice=false;};
struct Choice {std::string key,label; bool operator==(const Choice &) const = default;};
struct IntegrationSpec {std::string id,label;};
struct IntegrationVerification {std::string id,summary;bool checking=false;};
class WorkspaceModel;
// A row owns only presentation state; grants and login authority stay with
// the injected provider and the publishing service.
struct IntegrationTarget final {
    std::string id,label;
    ii::core::Observable<std::string> status{"Not connected"},buttonText{"Log in"};
    ii::core::Observable<bool> loginEnabled{false},verifyVisible{false},verifyEnabled{false};
    std::weak_ptr<WorkspaceModel> owner;
    [[nodiscard]] ii::core::Result<void> requestLogin();
    [[nodiscard]] ii::core::Result<void> requestVerification();
    [[nodiscard]] ii::core::Result<void> requestGuide();
    void login() {(void)requestLogin();}
    void verify() {(void)requestVerification();}
    void guide() {(void)requestGuide();}
};
struct Category final {
    std::string id,label;
    ii::core::Observable<bool> selected{false};
    std::weak_ptr<WorkspaceModel> owner;
    void choose();
};
struct Field final {
    std::string id,label,category;
    bool isChoice=false;
    std::vector<std::string> options,choiceKeys;
    ii::core::Observable<std::string> value;
    ii::core::Observable<bool> editable{false};
    ii::core::Observable<int> index{0};
    std::weak_ptr<WorkspaceModel> owner;
    [[nodiscard]] ii::core::Result<void> edit(std::string);
    [[nodiscard]] ii::core::Result<void> select(int);
    void edited(std::string input) {(void)edit(std::move(input));}
    void selected(int input) {(void)select(input);}
  private:
    friend class WorkspaceModel;
    std::uint64_t projectionVersion_=0;
};
[[nodiscard]] std::vector<CategorySpec> parseCatalog(std::string_view source);
class WorkspaceModel final : public std::enable_shared_from_this<WorkspaceModel> {
  public:
    using WriteHandler=std::function<ii::core::Result<void>(std::string,std::string,std::string)>;
    using IntegrationLoginHandler=std::function<ii::core::Result<void>(std::string)>;
    using IntegrationSetupHandler=std::function<ii::core::Result<void>(std::string)>;
    using PinterestBeginHandler=std::function<ii::core::Result<void>(std::string,std::string,std::string)>;
    using PinterestBoardHandler=std::function<ii::core::Result<void>(int)>;
    using PrepareCallbackHandler=std::function<ii::core::Result<std::string>()>;
    using CopyCallbackHandler=std::function<ii::core::Result<void>(std::string_view)>;
    using AccountUrlOpener=std::function<ii::core::Result<void>(std::string_view)>;
    static std::shared_ptr<WorkspaceModel> create(std::vector<CategorySpec>);
    [[nodiscard]] ii::core::Result<void> select(std::string_view);
    [[nodiscard]] ii::core::Result<void> setSnapshot(std::string,std::vector<FieldSpec>);
    [[nodiscard]] ii::core::Result<void> clearSnapshot(std::string_view);
    [[nodiscard]] ii::core::Result<void> setChoices(std::string,std::string,std::vector<Choice>,bool available);
    [[nodiscard]] ii::core::Result<void> edit(std::string_view category,std::string_view key,std::string value);
    void setWriteHandler(WriteHandler);
    // The host owns platform URL access and supplies both destinations. The
    // model never opens a browser or treats navigation as a license grant.
    void setAccountActions(std::string societyUrl,std::string pricingUrl,AccountUrlOpener);
    [[nodiscard]] ii::core::Result<void> openSocietyAccount();
    [[nodiscard]] ii::core::Result<void> openLicensePricing();
    [[nodiscard]] ii::core::Result<void> setCategoryWriteHandler(std::string,WriteHandler);
    [[nodiscard]] ii::core::Result<void> setCategoryStatus(std::string,std::string);
    [[nodiscard]] ii::core::Result<void> setIntegrationTargets(std::vector<IntegrationSpec>);
    [[nodiscard]] ii::core::Result<void> setManualIntegrationTargets(std::vector<IntegrationSpec>);
    [[nodiscard]] ii::core::Result<void> setIntegrationAccounts(std::vector<std::string>);
    [[nodiscard]] ii::core::Result<void> setIntegrationVerifications(std::vector<IntegrationVerification>);
    void setIntegrationLoginHandler(IntegrationLoginHandler);
    void setIntegrationVerifyHandler(IntegrationLoginHandler);
    void setIntegrationGuideOpener(std::function<ii::core::Result<void>(std::string_view)>);
    [[nodiscard]] ii::core::Result<void> openIntegrationGuide();
    // Setup input is transient. Credentials themselves are owned by the
    // injected account service, never by persisted preference snapshots.
    void setIntegrationSetupHandlers(IntegrationSetupHandler,IntegrationSetupHandler,std::function<void()> = {});
    void setMastodonManualHandler(IntegrationSetupHandler);
    void setPinterestSetupHandlers(PinterestBeginHandler,IntegrationSetupHandler,PinterestBoardHandler);
    void setPinterestCallbackHandlers(PrepareCallbackHandler,CopyCallbackHandler);
    void setIntegrationReloadHandler(IntegrationSetupHandler);
    void setIntegrationBoards(std::vector<std::string>);
    [[nodiscard]] ii::core::Result<void> showIntegrationSetup(std::string);
    [[nodiscard]] ii::core::Result<void> beginIntegrationSetup();
    [[nodiscard]] ii::core::Result<void> beginManualMastodonSetup();
    [[nodiscard]] ii::core::Result<void> finishIntegrationSetup();
    [[nodiscard]] ii::core::Result<void> reloadIntegrationSetup();
    [[nodiscard]] ii::core::Result<void> prepareIntegrationCallback();
    [[nodiscard]] ii::core::Result<void> copyIntegrationCallback();
    void editIntegrationRedirect(std::string);
    void cancelIntegrationSetup();
    void setIntegrationSetupStatus(std::string,bool);
    // Buffer's public app registration belongs to Dreamscapes. The customer
    // supplies only their OAuth consent and explicit organization/channel choices.
    using BufferAction=std::function<ii::core::Result<void>()>;
    using BufferChoice=std::function<ii::core::Result<void>(int)>;
    void setBufferHandlers(BufferAction,IntegrationSetupHandler,BufferAction,BufferChoice,BufferChoice,BufferAction,BufferAction);
    [[nodiscard]] ii::core::Result<void> showBufferSetup();
    [[nodiscard]] ii::core::Result<void> beginBufferSetup();
    [[nodiscard]] ii::core::Result<void> finishBufferSetup();
    [[nodiscard]] ii::core::Result<void> refreshBufferOrganizations();
    [[nodiscard]] ii::core::Result<void> chooseBufferOrganization(int);
    [[nodiscard]] ii::core::Result<void> chooseBufferChannel(int);
    [[nodiscard]] ii::core::Result<void> acknowledgeBufferQueue();
    [[nodiscard]] ii::core::Result<void> disconnectBuffer();
    void setBufferOrganizations(std::vector<std::string>);
    void setBufferChannels(std::vector<std::string>);
    void setBufferStatus(std::string,bool);
    void sizeChanged(double,double,double);
    ii::core::Observable<std::vector<std::shared_ptr<Category>>> categories;
    ii::core::Observable<std::vector<std::shared_ptr<Field>>> fields;
    ii::core::Observable<std::vector<std::shared_ptr<IntegrationTarget>>> integrations;
    ii::core::Observable<std::vector<std::shared_ptr<IntegrationTarget>>> manualIntegrations;
    ii::core::Observable<std::string> category,status{"Settings unavailable"};
    // Account guidance is presentation only; the host owns license decisions.
    ii::core::Observable<std::string> accountGuidance{"Open Society to verify your license, or view plans and pricing."};
    ii::core::Observable<std::string> integrationSetup,integrationServer,integrationCode,integrationSetupStatus,integrationVerificationStatus,
        integrationClientId,integrationClientSecret,integrationRedirect,integrationActionText{"Connect"};
    ii::core::Observable<std::string> integrationGuideTitle,integrationGuideText;
    ii::core::Observable<bool> integrationGuideVisible{false};
    ii::core::Observable<std::vector<std::string>> integrationBoards;
    ii::core::Observable<int> integrationBoardIndex{0};
    ii::core::Observable<bool> integrationBusy{false},integrationHasBoards{false},integrationDeviceCallback{false},integrationMastodonManual{false};
    ii::core::Observable<std::vector<std::string>> bufferOrganizations,bufferChannels,bufferDeliveryOptions{{"Automatic publishing","Mobile notification · manual publishing"}};
    ii::core::Observable<int> bufferOrganizationIndex{-1},bufferChannelIndex{-1},bufferDeliveryIndex{0};
    ii::core::Observable<std::string> bufferStatus{"Not connected"};
    ii::core::Observable<bool> bufferBusy{false};
    ii::core::Observable<bool> available{false};
    ii::core::Observable<bool> accountActionsAvailable{false};
    ii::core::Observable<double> width{1},height{1},sidebarWidth{1},detailWidth{1};
  private:
    friend struct Field;
    friend struct IntegrationTarget;
    explicit WorkspaceModel(std::vector<CategorySpec>);
    void start();
    void project();
    [[nodiscard]] std::shared_ptr<Field> makeField(const std::string &,const FieldSpec &);
    [[nodiscard]] bool fieldEditable(const std::string &,const FieldSpec &) const;
    [[nodiscard]] WriteHandler writeHandler(std::string_view) const;
    [[nodiscard]] ii::core::Result<void> writable() const;
    [[nodiscard]] ii::core::Result<void> openAccountUrl(const std::string &);
    [[nodiscard]] ii::core::Result<void> requireCurrentField(const Field *) const;
    [[nodiscard]] ii::core::Result<void> requestIntegrationLogin(const IntegrationTarget *);
    [[nodiscard]] ii::core::Result<void> requestIntegrationVerification(const IntegrationTarget *);
    [[nodiscard]] ii::core::Result<void> requestIntegrationGuide(const IntegrationTarget *);
    void updateIntegrationRows();
    const std::thread::id owner_=std::this_thread::get_id();
    std::vector<CategorySpec> catalog_;
    std::map<std::string,std::vector<FieldSpec>,std::less<>> snapshots_;
    struct Choices {std::vector<Choice> entries; bool available=false;};
    std::map<std::pair<std::string,std::string>,Choices> choices_;
    std::map<std::string,WriteHandler,std::less<>> categoryWrites_;
    std::map<std::string,std::string,std::less<>> categoryStatus_;
    WriteHandler write_;
    std::string societyUrl_,pricingUrl_;
    AccountUrlOpener accountUrlOpener_;
    IntegrationLoginHandler integrationLogin_;
    IntegrationLoginHandler integrationVerify_;
    std::function<ii::core::Result<void>(std::string_view)> integrationGuideOpener_;
    std::string integrationGuideUrl_;
    IntegrationSetupHandler integrationBegin_,integrationFinish_;
    IntegrationSetupHandler mastodonManual_;
    std::function<void()> integrationCancel_;
    PinterestBeginHandler pinterestBegin_;
    IntegrationSetupHandler pinterestExchange_;
    IntegrationSetupHandler integrationReload_;
    PinterestBoardHandler pinterestBoard_;
    PrepareCallbackHandler pinterestPrepareCallback_;
    CopyCallbackHandler pinterestCopyCallback_;
    BufferAction bufferBegin_,bufferRefresh_,bufferAcknowledge_,bufferDisconnect_;
    IntegrationSetupHandler bufferFinish_;
    BufferChoice bufferChooseOrganization_,bufferChooseChannel_;
    std::string preparedCallback_;
    std::vector<std::string> integrationAccounts_;
    std::map<std::string,IntegrationVerification,std::less<>> integrationVerifications_;
    std::uint64_t snapshotRevision_=0,projectionVersion_=0;
    bool projecting_=false,projectionPending_=false,selecting_=false,selectionPending_=false;
    bool updatingIntegrations_=false,integrationUpdatePending_=false;
};
}
