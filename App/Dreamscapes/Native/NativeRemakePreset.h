#pragma once

#include "Dreamscapes/Views/Home/NativeCanvasWorkspace.h"
#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <vector>

namespace dreamscapes::native {
// Adapts the existing canvas preset data to the remake panel. The owner injects
// cancellation; document mutations remain in the canvas model's create handler.
class RemakePresetModel final : public std::enable_shared_from_this<RemakePresetModel> {
  public:
    static std::shared_ptr<RemakePresetModel> create(std::shared_ptr<canvas::WorkspaceModel>,std::function<void()> cancel);
    // Sends the cancellation request without touching document data.
    void cancel();
    // Update finite viewport dimensions provided by the host.
    void sizeChanged(double,double);
    std::shared_ptr<canvas::WorkspaceModel> workspace;
    ii::core::Observable<std::string> categoryName;
    ii::core::Observable<bool> hasResults{false};
    ii::core::Observable<double> width{ii::gui::HostOptions{}.size.width},height{ii::gui::HostOptions{}.size.height};
  private:
    RemakePresetModel(std::shared_ptr<canvas::WorkspaceModel>,std::function<void()>);
    void start();
    void synchronizeCategory();
    std::function<void()> cancel_;
    std::vector<ii::core::ObservableSubscription> categoryObservers_;
    ii::core::ObservableSubscription presetsObserver_;
};

// Mount the Figma-derived LVUI panel with the injected canvas draft model.
[[nodiscard]] ii::core::Result<void> buildRemakePreset(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                      std::shared_ptr<RemakePresetModel>);
} // namespace dreamscapes::native

// LVUI adapter; popup widget handles are borrowed for the active view only.
class NativeRemakePresetBackend final {
  public:
    explicit NativeRemakePresetBackend(std::shared_ptr<dreamscapes::native::RemakePresetModel>);
    void attachMenus(ii::gui::Widget,ii::gui::Widget,ii::gui::Widget,ii::gui::Widget);
    void openCategories();
    void openPresets();
    void sizeChanged(double w,double h) {model->sizeChanged(w,h);}
    void search(std::string value) {(void)model->workspace->search(std::move(value));}
    void editWidth(std::string value) {(void)model->workspace->edit("draftWidth",std::move(value));}
    void editHeight(std::string value) {(void)model->workspace->edit("draftHeight",std::move(value));}
    void editPpi(std::string value) {(void)model->workspace->edit("resolution",std::move(value));}
    void custom() {(void)model->workspace->customSize();}
    void pixels() {(void)model->workspace->changeUnit("px");}
    void millimeters() {(void)model->workspace->changeUnit("mm");}
    void inches() {(void)model->workspace->changeUnit("in");}
    void white() {(void)model->workspace->edit("canvasBackground","White");}
    void transparent() {(void)model->workspace->edit("canvasBackground","Transparent");}
    void black() {(void)model->workspace->edit("canvasBackground","Black");}
    void create() {(void)model->workspace->createCanvas();}
    void cancel() {model->cancel();}
    std::shared_ptr<dreamscapes::native::RemakePresetModel> model;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::canvas::Category>>> &categories;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::canvas::Preset>>> &presets;
    ii::core::Observable<std::string> &categoryName,&query,&selectionName,&widthText,&heightText,&ppiText,&unit,&background,&status;
    ii::core::Observable<bool> &hasResults,&canCreate;
    ii::core::Observable<double> &width,&height;
  private:
    ii::gui::Widget categoryMenu_,categoryAnchor_,presetMenu_,presetAnchor_;
};
