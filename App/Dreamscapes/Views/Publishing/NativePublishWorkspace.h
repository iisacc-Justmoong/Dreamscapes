#pragma once
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include "NativePublicationService.h"
#include <iiSocialIntegration>
#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace dreamscapes::editor {class FramePresenter;}
namespace dreamscapes::publishing {
class WorkspaceModel;
class PublicationMediaModel;
struct PreparedPublicationMedia;
struct ReviewField final {
    std::string id,label,platform,heading;
    bool isText=false,isChoice=false,isToggle=false;
    ii::core::Observable<std::vector<std::string>> options;
    ii::core::Observable<std::string> text,origin,status;
    ii::core::Observable<bool> checked{false},editable{false},overridden{false};
    ii::core::Observable<int> index{0};
    std::weak_ptr<WorkspaceModel> owner;
    [[nodiscard]] ii::core::Result<void> edit(std::string);
    [[nodiscard]] ii::core::Result<void> select(int);
    [[nodiscard]] ii::core::Result<void> toggle(bool);
    [[nodiscard]] ii::core::Result<void> reset();
    void edited(std::string value) {(void)edit(std::move(value));}
    void selected(int value) {(void)select(value);}
    void toggled(bool value) {(void)toggle(value);}
    void resetOverride() {(void)reset();}
  private:
    friend class WorkspaceModel;
    std::vector<std::string> choices_;
    std::uint64_t documentGeneration_=0;
};
// A review row is an immutable projection of one planned post. It owns no
// media or credentials; the current publication plan owns the upload data.
struct PlannedPostView final {
    std::string id,heading,text,media,alternatives,reply;
    std::shared_ptr<const ii::gui::RasterImage> thumbnail;
    bool hasThumbnail=false,isPin=false;
    std::size_t planIndex=0;
    ii::core::Observable<bool> canCopy{false},pinSelected{false};
    std::weak_ptr<WorkspaceModel> owner;
    [[nodiscard]] ii::core::Result<void> copyText();
    [[nodiscard]] ii::core::Result<void> choosePin(bool);
    void copy() {(void)copyText();}
    void choose(bool value) {(void)choosePin(value);}
};
struct Target final {
    std::string id,name;
    bool official=false;
    ii::core::Observable<bool> selected{false},included{false},needsConfirmation{false};
    ii::core::Observable<std::string> selectionStatus,accountStatus,resultStatus;
    std::weak_ptr<WorkspaceModel> owner;
    void choose();
    void setIncluded(bool);
    void confirmChecked();
};
class WorkspaceModel final : public std::enable_shared_from_this<WorkspaceModel> {
  public:
    static std::shared_ptr<WorkspaceModel> create(std::shared_ptr<native::DocumentSession>);
    [[nodiscard]] ii::core::Result<void> select(std::string_view);
    [[nodiscard]] ii::core::Result<void> setTargetIncluded(std::string_view,bool);
    [[nodiscard]] ii::core::Result<void> editTitle(std::string);
    [[nodiscard]] ii::core::Result<void> editDescription(std::string);
    [[nodiscard]] ii::core::Result<void> setReviewSource(iiSocialIntegration::ReviewSource);
    [[nodiscard]] ii::core::Result<void> setThreaded(bool);
    void setPublicationService(std::shared_ptr<PublicationService>);
    [[nodiscard]] ii::core::Result<void> publish();
    using BufferPublish=std::function<ii::core::Result<void>(std::string,iiSocialIntegration::PublicationPlan,std::shared_ptr<const void>)>;
    void setBufferPublishHandler(BufferPublish);
    void setBufferAvailability(bool,std::string,std::string platform = {});
    [[nodiscard]] ii::core::Result<void> publishToBuffer();
    using ManualExport=std::function<ii::core::Result<void>(std::vector<std::filesystem::path>,std::shared_ptr<const void>)>;
    using OpenPlatform=std::function<ii::core::Result<void>(std::string_view)>;
    using CopyCaption=std::function<ii::core::Result<void>(std::string_view)>;
    void setManualExportHandler(ManualExport);
    void setManualExportStatus(std::string,bool available,bool busy);
    void setOpenPlatformHandler(OpenPlatform);
    void setCopyCaptionHandler(CopyCaption);
    [[nodiscard]] ii::core::Result<void> exportManualMedia();
    [[nodiscard]] ii::core::Result<void> openManualPlatform();
    [[nodiscard]] ii::core::Result<void> copyManualCaption();
    [[nodiscard]] ii::core::Result<void> confirmProviderChecked(std::string_view);
    [[nodiscard]] std::shared_ptr<ReviewField> reviewField(std::string_view) const;
    void closeReview();
    [[nodiscard]] ii::core::Result<void> setStage(int);
    void setManageAccountsHandler(std::function<ii::core::Result<void>()>);
    [[nodiscard]] ii::core::Result<void> manageAccounts();
    void setDraftSaveHandler(std::function<ii::core::Result<void>()>);
    void setDraftSaveAvailable(bool);
    void setDraftMessage(std::string);
    [[nodiscard]] ii::core::Result<void> saveDraft();
    void setFramePresenter(std::shared_ptr<editor::FramePresenter>);
    void setMediaModel(std::shared_ptr<PublicationMediaModel>);
    void setVisible(bool);
    void previewSizeChanged(double,double);
    void listSizeChanged(double,double);
    [[nodiscard]] const iiSocialIntegration::PublicationPlan &plan() const noexcept {return plan_;}
    std::shared_ptr<native::DocumentSession> document() const {return document_;}
    void sizeChanged(double,double,double maximumPanel);
    ii::core::Observable<std::vector<std::shared_ptr<Target>>> targets;
    ii::core::Observable<std::vector<std::shared_ptr<ReviewField>>> reviewFields;
    ii::core::Observable<std::vector<std::shared_ptr<PlannedPostView>>> plannedPostViews;
    ii::core::Observable<std::string> platformName,policyText,planText{"Media not prepared"},renderStatus{"Canvas renderer unavailable"},draftMessage,publicationStatus,manualStatus,openPlatformText{"Open platform"};
    ii::core::Observable<std::string> previewIssues;
    ii::core::Observable<std::string> bufferStatus;
    ii::core::Observable<std::uint64_t> maximumMedia{0},plannedPosts{0};
    ii::core::Observable<int> stage{0};
    ii::core::Observable<bool> canPublish{false},canThread{false},threaded{false},hasFrame{false},canSaveDraft{false},reviewOpen{false},canExportManual{false},canOpenPlatform{false},canCopyCaption{false};
    ii::core::Observable<double> width{1},height{1},contentWidth{1},panelWidth{1},previewWidth{1},previewHeight{1};
    ii::core::Observable<double> listWidth{1},listHeight{1};
    ii::core::Observable<double> railWidth{1},editorWidth{1},detailWidth{1};
    ii::core::Observable<bool> showDetail{false};
    ii::core::Observable<bool> canPublishToBuffer{false};
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> renderedFrame;
  private:
    friend struct ReviewField;
    friend struct Target;
    friend struct PlannedPostView;
    explicit WorkspaceModel(std::shared_ptr<native::DocumentSession>);
    void start();
    void synchronizeMetadata();
    void synchronizeReviewFields(const iiSharedCanvas::Document *);
    [[nodiscard]] ii::core::Result<std::vector<PublicationRequest>> publicationRequests() const;
    void synchronizePublication();
    [[nodiscard]] ii::core::Result<void> validateReviewField(const ReviewField *) const;
    void rebuild();
    [[nodiscard]] ii::core::Result<void> writable() const;
    const std::thread::id owner_=std::this_thread::get_id();
    std::shared_ptr<native::DocumentSession> document_;
    ii::core::ObservableSubscription documentRevision_,documentVisual_,documentGeneration_,documentFrame_,documentAccess_;
    ii::core::ObservableSubscription imageObserver_,statusObserver_;
    ii::core::ObservableSubscription mediaObserver_,mediaStatusObserver_;
    ii::core::ObservableSubscription publicationAccounts_,publicationVerification_,publicationBusy_,publicationStatus_,publicationOutcomes_,publicationReconciliation_;
    std::shared_ptr<editor::FramePresenter> framePresenter_;
    std::shared_ptr<PublicationMediaModel> mediaModel_;
    std::shared_ptr<PublicationService> publicationService_;
    std::shared_ptr<const PreparedPublicationMedia> mediaLease_;
    bool visible_=false;
    std::optional<iiSocialIntegration::Platform> platform_;
    std::string platformKey_,settingError_;
    std::optional<iiSocialIntegration::ReviewSource> source_;
    // Per-Pin choices are session-only and invalidated whenever the source or
    // document changes, so a stale review can never authorize another Pin.
    std::vector<bool> selectedPinterestPins_;
    iiSocialIntegration::ReviewOptions options_;
    iiSocialIntegration::PublicationPlan plan_;
    std::function<ii::core::Result<void>()> saveDraft_;
    std::function<ii::core::Result<void>()> manageAccounts_;
    ManualExport manualExport_;
    OpenPlatform openPlatform_;
    CopyCaption copyCaption_;
    BufferPublish bufferPublish_;
    // The selected account is independent of the review destination. A send
    // button must never imply that another channel can accept the review.
    std::string bufferPlatform_;
    bool bufferAvailable_=false;
    bool manualExportAvailable_=false,manualExportBusy_=false;
    bool draftSaveAvailable_=false;
    bool synchronizing_=false,pending_=false,rebuilding_=false,rebuildPending_=false;
    std::uint64_t mediaEpoch_=0;
    std::string fieldsPlatform_;
    std::uint64_t fieldsGeneration_=0;
};
}
