#pragma once
#include "NativeLightPanel.h"
#include <iiGUI>

namespace dreamscapes::editor {
// Owner-thread view model for the Figma Gaussian inspector. The reused raster
// adjustment controller owns worker requests and never mutates live pixels
// before a checked commit. The document and executor are explicitly supplied.
class EffectsInspectorModel final : public std::enable_shared_from_this<EffectsInspectorModel> {
public:
    static std::shared_ptr<EffectsInspectorModel> create(std::shared_ptr<native::DocumentSession>,ii::runtime::EventLoop &,
        std::shared_ptr<iiSharedCanvas::FrameRenderExecutor>,std::string_view controls,std::string_view defaults);
    ~EffectsInspectorModel();
    [[nodiscard]] std::shared_ptr<LightField> radius() const {return controller_->field("radius");}
    void setVisible(bool);
    void setViewport(double,double);
    void sizeChanged(double,double,double);
    [[nodiscard]] ii::core::Result<void> requestPreview();
    [[nodiscard]] ii::core::Result<void> apply();
    void close();
    ii::core::Observable<bool> hasBoard{false};
    ii::core::Observable<std::string> target,boardName;
    ii::core::Observable<double> width{1},height{1},contentWidth{1};
    ii::core::Observable<bool> &available,&busy,&canPreview,&canApply;
    ii::core::Observable<std::string> &status,&availability,&title;
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> &previewImage;
private:
    EffectsInspectorModel(std::shared_ptr<native::DocumentSession>,std::shared_ptr<LightPanelModel>);
    void start();
    void updateTarget();
    std::shared_ptr<native::DocumentSession> document_;
    std::shared_ptr<LightPanelModel> controller_;
    ii::core::ObservableSubscription boardObserver_,selectionObserver_,generationObserver_,revisionObserver_;
    bool active_=true;
};
[[nodiscard]] ii::core::Result<void> buildEffectsInspector(ii::gui::WidgetBuilder &,ii::gui::Widget,std::shared_ptr<EffectsInspectorModel>);
[[nodiscard]] std::shared_ptr<ii::gui::NativeViewSource> effectsInspectorSource(std::shared_ptr<EffectsInspectorModel>);
}

class NativeEffectsInspectorBackend final {
public:
    explicit NativeEffectsInspectorBackend(std::shared_ptr<dreamscapes::editor::EffectsInspectorModel> value)
        :model(std::move(value)),radius(model->radius()),width(model->width),height(model->height),contentWidth(model->contentWidth),
         title(model->title),target(model->target),boardName(model->boardName),status(model->status),availability(model->availability),
         radiusText(radius->text),hasBoard(model->hasBoard),available(model->available),busy(model->busy),
         canPreview(model->canPreview),canApply(model->canApply) {}
    std::function<void(double,double)> sizeHandler(double inset);
    void editRadius(std::string text) {radius->edited(std::move(text));}
    void submitRadius() {radius->submitted();}
    void preview() {(void)model->requestPreview();}
    void apply() {(void)model->apply();}
    std::shared_ptr<dreamscapes::editor::EffectsInspectorModel> model;
    std::shared_ptr<dreamscapes::editor::LightField> radius;
    ii::core::Observable<double> &width,&height,&contentWidth;
    ii::core::Observable<std::string> &title,&target,&boardName,&status,&availability,&radiusText;
    ii::core::Observable<bool> &hasBoard,&available,&busy,&canPreview,&canApply;
};
