#pragma once

#include "NativeDocumentSession.h"
#include <LVUI>
#include <iiGUI>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dreamscapes::native {
using RemakeNavigation=lvui::native::CollectionNavigationBinding<ii::gui::BasicCollectionNavigation>;
class RemakeNavigatorBinding;

// Presentation-only snapshot of a document's artboards. The owner injects
// selection orchestration; the model never accesses document storage itself.
class RemakeNavigatorModel final {
  public:
    using Handler=std::function<ii::core::Result<void>(std::string)>;
    using AddHandler=std::function<ii::core::Result<void>()>;
    using RenameHandler=std::function<ii::core::Result<void>(std::string,std::string)>;
    using MoveHandler=std::function<ii::core::Result<void>(std::string,std::size_t)>;
    explicit RemakeNavigatorModel(Handler handler,AddHandler add={},RenameHandler rename={},MoveHandler move={},AddHandler properties={})
        : handler_(std::move(handler)),add_(std::move(add)),rename_(std::move(rename)),move_(std::move(move)),properties_(std::move(properties)) {
        (void)canAdd.set(bool(add_));
    }
    // Replace displayed rows with the caller's current document snapshot.
    void update(std::vector<DocumentArtboardRow>);
    // Forward a valid stable identifier and expose any error to the view.
    [[nodiscard]] ii::core::Result<void> select(std::string);
    // Request the externally supplied artboard creation flow when available.
    [[nodiscard]] ii::core::Result<void> requestAdd();
    [[nodiscard]] ii::core::Result<void> requestProperties();
    // Draft edits stay in this presentation model until the explicit request.
    void editName(std::string);
    [[nodiscard]] ii::core::Result<void> requestRename();
    // Direction is one neighboring row; handlers own document mutation.
    [[nodiscard]] ii::core::Result<void> moveSelected(int direction);
    // Ignore transient empty viewport measurements during host initialization.
    void sizeChanged(double,double);
    ii::core::Observable<std::vector<DocumentArtboardRow>> rows;
    ii::core::Observable<std::string> selected,count,status,draftName;
    ii::core::Observable<bool> hasRows{false},canAdd{false},canRename{false},canMoveUp{false},canMoveDown{false},canProperties{false};
    ii::core::Observable<double> width{ii::gui::HostOptions{}.size.width},height{ii::gui::HostOptions{}.size.height};
  private:
    Handler handler_;
    AddHandler add_;
    RenameHandler rename_;
    MoveHandler move_;
    AddHandler properties_;
    void updateEditing();
};

// Mount an LVUI navigator. The caller owns the model for the mount lifetime.
[[nodiscard]] ii::core::Result<void> buildRemakeNavigator(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                         std::shared_ptr<RemakeNavigatorModel>);
// Builds the compact horizontal presentation of the same navigation model.
[[nodiscard]] ii::core::Result<void> buildRemakeCompactNavigator(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                                std::shared_ptr<RemakeNavigatorModel>);
} // namespace dreamscapes::native

// Collection interaction state is owned by the mounted LVUI scope.
class NativeRemakeNavigatorNavigationScope final {
    std::shared_ptr<dreamscapes::native::RemakeNavigation> value_;
  public:
    dreamscapes::native::RemakeNavigation::StateSource &state;
    NativeRemakeNavigatorNavigationScope();
    std::shared_ptr<dreamscapes::native::RemakeNavigation> shared() const {return value_;}
    void configure(lvui::native::CollectionNavigationOptions options) {value_->configure(options);}
    bool is_selected(std::string_view key) const {return value_->is_selected(key);}
    template<class... Args> auto focus_at(Args &&...args) {return value_->focus_at(std::forward<Args>(args)...);}
    template<class... Args> auto command(Args &&...args) {return value_->command(std::forward<Args>(args)...);}
};

// The adapter exposes only presentation data and the injected selection action.
class NativeRemakeNavigatorBackend final {
  public:
    explicit NativeRemakeNavigatorBackend(std::shared_ptr<dreamscapes::native::RemakeNavigatorModel> source)
        : model(std::move(source)),rows(model->rows),count(model->count),status(model->status),draftName(model->draftName),
          hasRows(model->hasRows),canAdd(model->canAdd),canRename(model->canRename),canMoveUp(model->canMoveUp),canMoveDown(model->canMoveDown),canProperties(model->canProperties),
          width(model->width),height(model->height) {}
    void bindNavigation(std::shared_ptr<dreamscapes::native::RemakeNavigation>);
    void sizeChanged(double width,double height) {model->sizeChanged(width,height);}
    void addArtboard() {(void)model->requestAdd();}
    void properties() {(void)model->requestProperties();}
    void editName(std::string value) {model->editName(std::move(value));}
    void renameArtboard() {(void)model->requestRename();}
    void moveUp() {(void)model->moveSelected(-1);}
    void moveDown() {(void)model->moveSelected(1);}
    void selectArtboard(std::string token) {(void)model->select(std::move(token));}
    std::shared_ptr<dreamscapes::native::RemakeNavigatorModel> model;
    ii::core::Observable<std::vector<dreamscapes::native::DocumentArtboardRow>> &rows;
    ii::core::Observable<std::string> &count,&status,&draftName;
    ii::core::Observable<bool> &hasRows,&canAdd,&canRename,&canMoveUp,&canMoveDown,&canProperties;
    ii::core::Observable<double> &width,&height;
  private:
    std::shared_ptr<dreamscapes::native::RemakeNavigatorBinding> binding_;
};
