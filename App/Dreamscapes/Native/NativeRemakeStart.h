#pragma once

#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace dreamscapes::native {
enum class RemakeStartAction { openDocument, newDocument };

// UI-thread data for the empty document view. The caller owns the command
// handler and decides what resources, if any, each explicit action may access.
class RemakeStartModel final {
  public:
    using Handler=std::function<ii::core::Result<void>(RemakeStartAction)>;
    explicit RemakeStartModel(Handler handler) : handler_(std::move(handler)) {}
    // Dispatches a user action and publishes any error without inventing success.
    [[nodiscard]] ii::core::Result<void> dispatch(RemakeStartAction);
    // Applies caller-provided LVUI metrics to a finite, positive viewport.
    void sizeChanged(double width,double height,double navigator,double inspector,double card,double compactThreshold);
    // Use the host's own initial geometry until its first layout notification.
    ii::core::Observable<double> width{ii::gui::HostOptions{}.size.width},height{ii::gui::HostOptions{}.size.height};
    ii::core::Observable<double> navigatorWidth{0},inspectorWidth{0},cardWidth{ii::gui::HostOptions{}.size.width};
    ii::core::Observable<bool> showSidebars{false};
    ii::core::Observable<std::string> status;
  private:
    Handler handler_;
};

// Builds the LVUI view on the UI thread. The caller supplies and retains the
// design icon bytes; no file or process access occurs in the view.
[[nodiscard]] ii::core::Result<void> buildRemakeStart(ii::gui::WidgetBuilder &,ii::gui::Widget,
    std::shared_ptr<RemakeStartModel>,std::string iconSvg);
} // namespace dreamscapes::native

// LVUI adapter retaining the injected presentation model for the mounted view.
class NativeRemakeStartBackend final {
  public:
    explicit NativeRemakeStartBackend(std::shared_ptr<dreamscapes::native::RemakeStartModel> source)
        : model(std::move(source)),width(model->width),height(model->height),navigatorWidth(model->navigatorWidth),
          inspectorWidth(model->inspectorWidth),cardWidth(model->cardWidth),showSidebars(model->showSidebars),
          status(model->status) {}
    // Capture design-system metrics without storing an independent theme.
    [[nodiscard]] std::function<void(double,double)> sizeHandler(double navigator,double inspector,double card,double threshold) {
        return [weak=std::weak_ptr(model),navigator,inspector,card,threshold](double w,double h) {
            if (auto value=weak.lock()) value->sizeChanged(w,h,navigator,inspector,card,threshold);
        };
    }
    void openDocument() {(void)model->dispatch(dreamscapes::native::RemakeStartAction::openDocument);}
    void newDocument() {(void)model->dispatch(dreamscapes::native::RemakeStartAction::newDocument);}
    std::shared_ptr<dreamscapes::native::RemakeStartModel> model;
    ii::core::Observable<double> &width,&height,&navigatorWidth,&inspectorWidth,&cardWidth;
    ii::core::Observable<bool> &showSidebars;
    ii::core::Observable<std::string> &status;
};
