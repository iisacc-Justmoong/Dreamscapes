#include "NativeRemakeNavigator.h"
#include "NativeRemakeNavigator.generated.h"
#include "NativeRemakeCompactNavigator.generated.h"
#include <algorithm>
#include <cmath>

namespace dreamscapes::native {
void RemakeNavigatorModel::update(std::vector<DocumentArtboardRow> value) {
    const auto oldKey=selected.get();const auto oldRows=rows.get();
    const auto old=std::ranges::find_if(oldRows,[&](const auto &row){return row.token==oldKey;});
    const auto current=std::ranges::find_if(value,[](const auto &row){return row.selected;});
    if (current==value.end()) (void)draftName.set({});
    else if (current->token!=oldKey || old==oldRows.end() || draftName.get()==old->name)
        (void)draftName.set(current->name);
    (void)selected.set(current==value.end()?std::string{}:current->token);
    (void)count.set(std::to_string(value.size()));
    (void)hasRows.set(!value.empty());
    (void)rows.set(std::move(value));
    updateEditing();
}
void RemakeNavigatorModel::updateEditing() {
    const auto &list=rows.get();const auto found=std::ranges::find_if(list,[&](const auto &row){return row.token==selected.get();});
    const bool valid=found!=list.end();
    (void)canProperties.set(valid && bool(properties_));
    (void)canRename.set(valid && bool(rename_) && !draftName.get().empty() && draftName.get()!=found->name);
    (void)canMoveUp.set(valid && bool(move_) && found!=list.begin());
    (void)canMoveDown.set(valid && bool(move_) && std::next(found)!=list.end());
}
void RemakeNavigatorModel::editName(std::string value) {(void)draftName.set(std::move(value));updateEditing();}
ii::core::Result<void> RemakeNavigatorModel::requestRename() {
    if (!canRename.get()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard name cannot be changed");
    auto result=rename_(selected.get(),draftName.get());
    (void)status.set(result?std::string{}:result.error().message);return result;
}
ii::core::Result<void> RemakeNavigatorModel::moveSelected(int direction) {
    if ((direction!=-1 && direction!=1) || (direction<0?!canMoveUp.get():!canMoveDown.get()))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard cannot be moved in that direction");
    const auto &list=rows.get();const auto found=std::ranges::find_if(list,[&](const auto &row){return row.token==selected.get();});
    const auto target=static_cast<std::size_t>(std::distance(list.begin(),found)+direction);
    auto result=move_(selected.get(),target);(void)status.set(result?std::string{}:result.error().message);return result;
}
ii::core::Result<void> RemakeNavigatorModel::select(std::string token) {
    if (std::ranges::none_of(rows.get(),[&](const auto &row){return row.token==token;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard is unavailable");
    if (!handler_) return ii::core::fail(ii::core::ErrorCode::unsupported,"Artboard selection is unavailable");
    auto result=handler_(std::move(token));
    (void)status.set(result?std::string{}:result.error().message);
    return result;
}
ii::core::Result<void> RemakeNavigatorModel::requestAdd() {
    if (!add_) return ii::core::fail(ii::core::ErrorCode::unsupported,"Artboard creation is unavailable");
    auto result=add_();
    (void)status.set(result?std::string{}:result.error().message);
    return result;
}
ii::core::Result<void> RemakeNavigatorModel::requestProperties() {
    if (!canProperties.get() || !properties_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Artboard properties are unavailable");
    auto result=properties_();(void)status.set(result?std::string{}:result.error().message);return result;
}
void RemakeNavigatorModel::sizeChanged(double w,double h) {
    if (!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0) return;
    (void)width.set(w); (void)height.set(h);
}

// Synchronizes LVUI collection selection with injected document state while
// avoiding feedback loops. Both owners remain valid for the mounted scope.
class RemakeNavigatorBinding final : public std::enable_shared_from_this<RemakeNavigatorBinding> {
  public:
    static std::shared_ptr<RemakeNavigatorBinding> create(std::shared_ptr<RemakeNavigatorModel> model,
                                                           std::shared_ptr<RemakeNavigation> navigation) {
        auto value=std::shared_ptr<RemakeNavigatorBinding>(new RemakeNavigatorBinding(std::move(model),std::move(navigation)));
        value->start(); return value;
    }
  private:
    RemakeNavigatorBinding(std::shared_ptr<RemakeNavigatorModel> model,std::shared_ptr<RemakeNavigation> navigation)
        : model_(std::move(model)),navigation_(std::move(navigation)) {}
    void start() {
        const std::weak_ptr<RemakeNavigatorBinding> weak=shared_from_this();
        selected_=model_->selected.observe([weak](const auto &,std::uint64_t){if (auto value=weak.lock()) value->fromModel();});
        rows_=model_->rows.observe([weak](const auto &,std::uint64_t){if (auto value=weak.lock()) value->fromModel();});
        fromModel();
        state_=navigation_->state.observe([weak](const auto &state,std::uint64_t) {
            if (auto value=weak.lock()) value->fromNavigation(state);
        });
    }
    void fromModel() {
        if (syncing_) return;
        struct Reset {bool &value; ~Reset(){value=false;}} reset{syncing_}; syncing_=true;
        const auto key=model_->selected.get();
        lvui::native::CollectionSelectionState state;
        state.current_key=key; state.anchor_key=key;
        if (!key.empty()) state.selected_keys.push_back(key);
        (void)navigation_->set_state(std::move(state));
    }
    void fromNavigation(const lvui::native::CollectionSelectionState &state) {
        if (syncing_ || state.current_key.empty() || state.current_key==model_->selected.get()) return;
        bool accepted=false;
        {
            struct Reset {bool &value; ~Reset(){value=false;}} reset{syncing_}; syncing_=true;
            accepted=bool(model_->select(state.current_key));
        }
        if (!accepted) fromModel();
    }
    std::shared_ptr<RemakeNavigatorModel> model_;
    std::shared_ptr<RemakeNavigation> navigation_;
    ii::core::ObservableSubscription selected_,rows_,state_;
    bool syncing_=false;
};

ii::core::Result<void> buildRemakeNavigator(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                           std::shared_ptr<RemakeNavigatorModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Remake navigator needs a model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeNavigatorBackend>([model] {return NativeRemakeNavigatorBackend(model);});
    return lvui_generated::NativeRemakeNavigator::build(builder,parent,[](auto &scope) {
        scope.backend_1.bindNavigation(scope.backend_0.shared());
    },nullptr,factories);
}
ii::core::Result<void> buildRemakeCompactNavigator(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                                  std::shared_ptr<RemakeNavigatorModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Remake navigator needs a model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeNavigatorBackend>([model] {return NativeRemakeNavigatorBackend(model);});
    return lvui_generated::NativeRemakeCompactNavigator::build(builder,parent,[](auto &) {},nullptr,factories);
}
} // namespace dreamscapes::native

NativeRemakeNavigatorNavigationScope::NativeRemakeNavigatorNavigationScope()
    : value_(std::make_shared<dreamscapes::native::RemakeNavigation>()),state(value_->state) {}
void NativeRemakeNavigatorBackend::bindNavigation(std::shared_ptr<dreamscapes::native::RemakeNavigation> navigation) {
    binding_=dreamscapes::native::RemakeNavigatorBinding::create(model,std::move(navigation));
}
