#pragma once

#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <string>

namespace dreamscapes::native {
enum class RemakeDocumentAction { home, openDocument, saveDocument, exportArtboards, generateImage, generateVideo };

// Document-shell presentation state. Borrowed observables and view sources
// remain valid through the explicitly supplied owner for the mounted lifetime.
class RemakeDocumentModel final : public std::enable_shared_from_this<RemakeDocumentModel> {
  public:
    using Handler=std::function<ii::core::Result<void>(RemakeDocumentAction)>;
    RemakeDocumentModel(ii::core::Observable<std::string> &documentTitle,ii::core::Observable<bool> &documentDirty,
        std::shared_ptr<ii::gui::NativeViewSource> navigatorView,std::shared_ptr<ii::gui::NativeViewSource> compactNavigatorView,
        std::shared_ptr<ii::gui::NativeViewSource> contentView,Handler handler,std::shared_ptr<void> owner);
    // Forward an explicit file action; errors are presented in the status bar.
    [[nodiscard]] ii::core::Result<void> dispatch(RemakeDocumentAction);
    // Apply viewport dimensions using metrics supplied by LVUI.
    void sizeChanged(double,double,double navigator,double bar,double footer,double compactThreshold,double inspector,double compactBar);
    // Replace the optional inspector and recalculate the current viewport.
    void showInspectorView(std::shared_ptr<ii::gui::NativeViewSource>);
    ii::core::Observable<std::string> &title;
    ii::core::Observable<bool> &dirty;
    std::shared_ptr<ii::gui::NativeViewSource> navigator,compactNavigator,content;
    ii::core::Observable<double> width{ii::gui::HostOptions{}.size.width},height{ii::gui::HostOptions{}.size.height};
    ii::core::Observable<double> navigatorWidth{0},contentWidth{ii::gui::HostOptions{}.size.width},bodyHeight{ii::gui::HostOptions{}.size.height},inspectorWidth{0};
    ii::core::Observable<std::shared_ptr<ii::gui::NativeViewSource>> inspector;
    ii::core::Observable<bool> showNavigator{false},showCompactNavigator{false},showInspector{false},canExport{false};
    ii::core::Observable<std::string> status;
  private:
    Handler handler_;
    std::shared_ptr<void> owner_;
    double navigatorMetric_=0,barMetric_=0,footerMetric_=0,thresholdMetric_=0,inspectorMetric_=0,compactMetric_=0;
};

// Builds only the LVUI shell; its content and file services are injected.
[[nodiscard]] ii::core::Result<void> buildRemakeDocument(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                        std::shared_ptr<RemakeDocumentModel>);
} // namespace dreamscapes::native

// The LVUI scope retains the supplied presentation state on the UI thread.
class NativeRemakeDocumentBackend final {
  public:
    explicit NativeRemakeDocumentBackend(std::shared_ptr<dreamscapes::native::RemakeDocumentModel> source)
        : model(std::move(source)),title(model->title),dirty(model->dirty),navigator(model->navigator),compactNavigator(model->compactNavigator),content(model->content),
          width(model->width),height(model->height),navigatorWidth(model->navigatorWidth),contentWidth(model->contentWidth),
          bodyHeight(model->bodyHeight),inspectorWidth(model->inspectorWidth),inspector(model->inspector),
          showNavigator(model->showNavigator),showCompactNavigator(model->showCompactNavigator),showInspector(model->showInspector),canExport(model->canExport),status(model->status) {}
    [[nodiscard]] std::function<void(double,double)> sizeHandler(double navigatorWidth,double bar,double footer,double threshold,double inspectorWidth,double compactHeight) {
        return [weak=std::weak_ptr(model),navigatorWidth,bar,footer,threshold,inspectorWidth,compactHeight](double w,double h) {
            if (auto value=weak.lock()) value->sizeChanged(w,h,navigatorWidth,bar,footer,threshold,inspectorWidth,compactHeight);
        };
    }
    void openDocument() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::openDocument);}
    void goHome() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::home);}
    void saveDocument() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::saveDocument);}
    void exportArtboards() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::exportArtboards);}
    void generateImage() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::generateImage);}
    void generateVideo() {(void)model->dispatch(dreamscapes::native::RemakeDocumentAction::generateVideo);}
    std::shared_ptr<dreamscapes::native::RemakeDocumentModel> model;
    ii::core::Observable<std::string> &title;
    ii::core::Observable<bool> &dirty;
    std::shared_ptr<ii::gui::NativeViewSource> navigator,compactNavigator,content;
    ii::core::Observable<double> &width,&height,&navigatorWidth,&contentWidth,&bodyHeight,&inspectorWidth;
    ii::core::Observable<std::shared_ptr<ii::gui::NativeViewSource>> &inspector;
    ii::core::Observable<bool> &showNavigator,&showCompactNavigator,&showInspector,&canExport;
    ii::core::Observable<std::string> &status;
};
