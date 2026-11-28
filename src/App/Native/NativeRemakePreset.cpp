#include "NativeRemakePreset.h"
#include "NativeRemakePreset.generated.h"
#include <LVUI>
#include <cmath>
#include <stdexcept>

namespace dreamscapes::native {
RemakePresetModel::RemakePresetModel(std::shared_ptr<canvas::WorkspaceModel> value,std::function<void()> cancel)
    : workspace(std::move(value)),cancel_(std::move(cancel)) {}
std::shared_ptr<RemakePresetModel> RemakePresetModel::create(std::shared_ptr<canvas::WorkspaceModel> workspace,
                                                            std::function<void()> cancel) {
    if (!workspace) throw std::invalid_argument("Remake preset requires a canvas model");
    auto value=std::shared_ptr<RemakePresetModel>(new RemakePresetModel(std::move(workspace),std::move(cancel)));
    value->start(); return value;
}
void RemakePresetModel::start() {
    const std::weak_ptr<RemakePresetModel> weak=shared_from_this();
    for (const auto &category:workspace->categories.get())
        categoryObservers_.push_back(category->selected.observe([weak](bool,std::uint64_t) {
            if (auto value=weak.lock()) value->synchronizeCategory();
        }));
    presetsObserver_=workspace->presets.observe([weak](const auto &rows,std::uint64_t) {
        if (auto value=weak.lock()) (void)value->hasResults.set(!rows.empty());
    },true);
    synchronizeCategory();
}
void RemakePresetModel::synchronizeCategory() {
    for (const auto &category:workspace->categories.get()) if (category->selected.get()) {
        (void)categoryName.set(category->name); return;
    }
    (void)categoryName.set("Choose category");
}
void RemakePresetModel::cancel() {if (cancel_) cancel_();}
void RemakePresetModel::sizeChanged(double w,double h) {
    if (!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0) return;
    (void)width.set(w); (void)height.set(h);
}
ii::core::Result<void> buildRemakePreset(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                        std::shared_ptr<RemakePresetModel> model) {
    if (!model || !model->workspace) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Remake preset needs a model");
    auto host=builder.content_host(parent,"remakePresetHost");
    if (!host) return std::unexpected(host.error());
    if (auto flex=host->set_flex(1); !flex) return flex;
    return host->set_content([host=*host,model=std::move(model)](ii::gui::WidgetBuilder &widgets) {
        using View=lvui_generated::NativeRemakePreset;
        std::shared_ptr<View::Scope> scope;
        auto factories=lvui::native::BackendFactories{}.with<NativeRemakePresetBackend>([model] {return NativeRemakePresetBackend(model);});
        if (auto built=View::build(widgets,{},[](auto &) {},&scope,factories); !built) return built;
        return widgets.on_publish([host,weak=std::weak_ptr(scope)] {
            if (auto owner=weak.lock()) {
                auto category=host.content_item("remakeCategoryMenu"), categoryAnchor=host.content_item("remakeCategoryButton");
                auto preset=host.content_item("remakePresetMenu"), presetAnchor=host.content_item("remakePresetButton");
                if (category && categoryAnchor && preset && presetAnchor)
                    owner->backend_0.attachMenus(*category,*categoryAnchor,*preset,*presetAnchor);
            }
        });
    });
}
} // namespace dreamscapes::native

NativeRemakePresetBackend::NativeRemakePresetBackend(std::shared_ptr<dreamscapes::native::RemakePresetModel> source)
    : model(std::move(source)),categories(model->workspace->categories),presets(model->workspace->presets),
      categoryName(model->categoryName),query(model->workspace->query),selectionName(model->workspace->selectionName),
      widthText(model->workspace->widthText),heightText(model->workspace->heightText),ppiText(model->workspace->ppiText),
      unit(model->workspace->unit),background(model->workspace->background),status(model->workspace->status),
      hasResults(model->hasResults),canCreate(model->workspace->canCreate),width(model->width),height(model->height) {}
void NativeRemakePresetBackend::attachMenus(ii::gui::Widget category,ii::gui::Widget categoryAnchor,
                                            ii::gui::Widget preset,ii::gui::Widget presetAnchor) {
    categoryMenu_=std::move(category);categoryAnchor_=std::move(categoryAnchor);
    presetMenu_=std::move(preset);presetAnchor_=std::move(presetAnchor);
}
void NativeRemakePresetBackend::openCategories() {
    if (auto anchor=categoryAnchor_.snapshot(); anchor && anchor->enabled && anchor->visible)
        (void)categoryMenu_.open_for(categoryAnchor_,0,anchor->bounds.height);
}
void NativeRemakePresetBackend::openPresets() {
    if (auto anchor=presetAnchor_.snapshot(); anchor && anchor->enabled && anchor->visible)
        (void)presetMenu_.open_for(presetAnchor_,0,anchor->bounds.height);
}
