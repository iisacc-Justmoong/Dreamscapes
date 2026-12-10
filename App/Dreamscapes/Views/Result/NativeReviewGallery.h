#pragma once

#include "NativeReviewNavigation.h"
#include "NativeReviewContext.h"
#include "NativeReviewCompare.h"
#include "Dreamscapes/Native/NativePreviewStatus.h"
#include <LVUI>
#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dreamscapes::review {
struct ReviewGalleryItem final {
    std::string key, token;
    vm::Value source;
    ii::core::Observable<std::string> title, reviewLabel;
    ii::core::Observable<std::string> mediaType,jobId,badge;
    ii::core::Observable<std::int64_t> ordinal{0};
    ii::core::Observable<bool> badgeVisible{false},rejected{false};
    ii::core::Observable<bool> selected{false}, focused{false};
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> thumbnail;
    ii::core::Observable<std::string> thumbnailAddress;
    std::weak_ptr<ReviewContextModel> contextOwner;
    void openMenu();
    void menuAction(int);
    [[nodiscard]] std::string shortlistLabel() const;
    [[nodiscard]] std::string rejectLabel() const;
    [[nodiscard]] std::string resetLabel() const;
    [[nodiscard]] std::string compareLabel() const;
    [[nodiscard]] std::string editLabel() const;
    [[nodiscard]] std::string saveFileLabel() const;
    [[nodiscard]] std::string savePhotosLabel() const;
    [[nodiscard]] bool canContextCompare() const;
    [[nodiscard]] bool canContextEdit() const;
    [[nodiscard]] bool canContextSaveFile() const;
    [[nodiscard]] bool canContextSavePhotos() const;
};

// Presentation only: a caller supplies real result values, preview images and
// edit/compare/export handlers. Missing handlers never fabricate an operation.
class ReviewGalleryModel final : public std::enable_shared_from_this<ReviewGalleryModel> {
  public:
    using Action = std::function<void(std::vector<vm::Value>)>;
    using Eligibility = ReviewContextModel::Eligibility;
    using Item = std::shared_ptr<ReviewGalleryItem>;
    static std::shared_ptr<ReviewGalleryModel> create(std::shared_ptr<Session> session);
    ~ReviewGalleryModel();
    ReviewGalleryModel(const ReviewGalleryModel &) = delete;
    ReviewGalleryModel &operator=(const ReviewGalleryModel &) = delete;

    ii::core::Observable<std::vector<Item>> items;
    ii::core::Observable<std::string> resultSummary, selectionSummary, editActionText{"Edit / apply selected"};
    ii::core::Observable<bool> canReview{false}, hasSelection{false};
    ii::core::Observable<bool> canEdit{false}, canCompare{false}, canExport{false};

    std::shared_ptr<Session> session() const;
    // Inspect only from the model's owning thread, including during teardown.
    bool active() const noexcept { return active_; }
    std::shared_ptr<ReviewNavigation> navigation() const;
    std::shared_ptr<ReviewContextModel> contextMenu() const;
    void bindNavigation(std::shared_ptr<dreamscapes::review::CollectionNavigation> navigation);
    bool setThumbnail(std::string_view key, const vm::Value &expectedSource,
                      std::shared_ptr<const ii::gui::RasterImage> image);
    // The resolver is called only by mounted rows; it can use LVUI::ImageIO
    // or an application provider and publish changes through Observable reads.
    void setImageResolver(std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> resolver);
    bool clearImageResolver(const std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> &expected);
    [[nodiscard]] std::shared_ptr<const ii::gui::RasterImage>
    imageForToken(std::string_view token, std::uint32_t width, std::uint32_t height) const;
    [[nodiscard]] std::optional<dreamscapes::native::PreviewStatus>
    previewStatusForToken(std::string_view token,std::uint32_t width,std::uint32_t height) const;
    struct ResolvedPreview final {
        std::shared_ptr<const ii::gui::RasterImage> image;
        std::string status;
        friend bool operator==(const ResolvedPreview &,const ResolvedPreview &)=default;
    };
    [[nodiscard]] ResolvedPreview previewForSource(std::string_view source,std::uint32_t width,std::uint32_t height) const;
    // Video results require an explicit eligibility policy from the owner;
    // callers that do not opt in retain the image-only contract.
    void setEditHandler(Action,Eligibility={},bool allowVideo=false);
    void setCompareHandler(Action);
    void setExportHandler(Action);
    void setDetailHandler(Action);
    void setSaveFileHandler(Action,Eligibility={});
    void setSavePhotosHandler(Action);
    void edit();
    void compare();
    void exportResults();
    void detail();
    void activate(std::string token);
    void openDetail(std::string token);
    void close();

  private:
    explicit ReviewGalleryModel(std::shared_ptr<Session> session);
    void requireOwner() const;
    void start();
    void update(const Change &change);
    void rebuildItems(const std::unordered_map<std::string, Item> *previous = nullptr);
    void updateItem(const Row &row);
    void updateActions();
    [[nodiscard]] bool canEditEntries(const std::vector<vm::Value> &) const;

    const std::thread::id owner_ = std::this_thread::get_id();
    std::shared_ptr<Session> session_;
    std::shared_ptr<ReviewNavigation> navigation_;
    std::shared_ptr<ReviewContextModel> context_;
    std::shared_ptr<ChangePort> observer_;
    std::unordered_map<std::string, Item> itemsByKey_;
    ii::core::Observable<std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>>> imageResolver_;
    Action edit_, compare_, export_, detail_;
    Eligibility editEligible_;
    bool editAllowsVideo_=false;
    bool active_ = true;
};
} // namespace dreamscapes::review

// LVUI owns this scope before the gallery backend. Shared ownership allows the
// product binding to retire independently without invalidating another owner.
class NativeReviewNavigationScope final {
    std::shared_ptr<dreamscapes::review::CollectionNavigation> value_;
    std::function<void()> detail_, edit_;

  public:
    dreamscapes::review::CollectionNavigation::StateSource &state;
    NativeReviewNavigationScope();
    std::shared_ptr<dreamscapes::review::CollectionNavigation> shared() const { return value_; }
    void configure(lvui::native::CollectionNavigationOptions options) {
        options.anchor_on_unselected_focus = true;
        value_->configure(options);
    }
    bool is_selected(std::string_view key) const { return value_->is_selected(key); }
    bool set_current(std::string key) { return value_->set_current(std::move(key)); }
    template <class... Args> auto focus_at(Args &&...args) { return value_->focus_at(std::forward<Args>(args)...); }
    void setDetailHandler(std::function<void()> handler) { detail_ = std::move(handler); }
    void setEditHandler(std::function<void()> handler) { edit_ = std::move(handler); }
    template <class Source, class... Args>
    auto command(const Source &source, lvui::native::CollectionCommand command, Args &&...args) {
        if (command == lvui::native::CollectionCommand::toggle) {
            if (detail_)
                detail_();
            return lvui::native::CollectionNavigationReply{.handled = true};
        }
        if (command == lvui::native::CollectionCommand::activate) {
            if (edit_)
                edit_();
            return lvui::native::CollectionNavigationReply{.handled = true};
        }
        return value_->command(source, command, std::forward<Args>(args)...);
    }
};

class NativeReviewGalleryBackend final {
  public:
    using Model = dreamscapes::review::ReviewGalleryModel;
    std::shared_ptr<dreamscapes::review::Session> session;
    std::shared_ptr<Model> model;
    std::shared_ptr<dreamscapes::review::CompareModel> comparison;
    ii::core::Observable<std::vector<Model::Item>> &items;
    ii::core::Observable<std::string> &resultSummary, &selectionSummary, &editActionText;
    ii::core::Observable<bool> &canReview, &hasSelection, &canEdit, &canCompare, &canExport;
    ii::core::Observable<bool> &comparing,&galleryVisible;
    ii::core::Observable<std::vector<dreamscapes::review::CompareModel::Item>> &compareItems;
    ii::core::Observable<std::string> &syncLabel;
    ii::core::Observable<double> &compareWidth,&compareHeight,&compareContentWidth,&compareGridHeight,
        &compareCellWidth,&compareCellHeight,&comparePaneHeight;
    NativeReviewGalleryBackend();
    explicit NativeReviewGalleryBackend(std::shared_ptr<dreamscapes::review::Session> session);
    void bindNavigation(std::shared_ptr<dreamscapes::review::CollectionNavigation> value) {
        model->bindNavigation(std::move(value));
    }
    void showAll() { session->setFilter("all"); }
    void showShortlisted() { session->setFilter("shortlisted"); }
    void showUnreviewed() { session->setFilter("unreviewed"); }
    void showRejected() { session->setFilter("rejected"); }
    void showImages() { session->setFilter("images"); }
    void showVideos() { session->setFilter("videos"); }
    void shortlist() { session->toggleReview(dreamscapes::review::State::Shortlisted); }
    void reject() { session->toggleReview(dreamscapes::review::State::Rejected); }
    void clearSelection() { session->clearSelection(); }
    void activate(std::string token) { model->activate(std::move(token)); }
    void openDetail(std::string token) { model->openDetail(std::move(token)); }
    void edit() { model->edit(); }
    void compare() { model->compare(); }
    void exportResults() { model->exportResults(); }
    std::function<void(double,double)> compareSizeHandler(double gap,double toolbar,double minimum) {
        const std::weak_ptr<dreamscapes::review::CompareModel> weak=comparison;
        return [weak,gap,toolbar,minimum](double w,double h) {if (auto p=weak.lock()) (void)p->setViewport(w,h,gap,toolbar,minimum);};
    }
    void closeCompare() {comparison->close();}
    void fitCompare() {(void)comparison->fit();}
    void actualCompare() {(void)comparison->actualSize();}
    void zoomInCompare() {if (auto item=comparison->activeItem()) (void)comparison->zoom(item,1.25);}
    void zoomOutCompare() {if (auto item=comparison->activeItem()) (void)comparison->zoom(item,.8);}
    void toggleCompareSync() {(void)comparison->setSynchronized(!comparison->synchronized.get());}
};
