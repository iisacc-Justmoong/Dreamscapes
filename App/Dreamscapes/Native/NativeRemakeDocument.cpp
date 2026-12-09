#include "NativeRemakeDocument.h"
#include "NativeRemakeDocument.generated.h"
#include <LVUI>
#include <algorithm>
#include <cmath>

namespace dreamscapes::native {
RemakeDocumentModel::RemakeDocumentModel(ii::core::Observable<std::string> &documentTitle,
    ii::core::Observable<bool> &documentDirty,std::shared_ptr<ii::gui::NativeViewSource> navigatorView,
    std::shared_ptr<ii::gui::NativeViewSource> compactNavigatorView,std::shared_ptr<ii::gui::NativeViewSource> contentView,
    Handler handler,std::shared_ptr<void> owner)
    : title(documentTitle),dirty(documentDirty),navigator(std::move(navigatorView)),
      compactNavigator(std::move(compactNavigatorView)),content(std::move(contentView)),
      handler_(std::move(handler)),owner_(std::move(owner)) {}
ii::core::Result<void> RemakeDocumentModel::dispatch(RemakeDocumentAction action) {
    if (!handler_) return ii::core::fail(ii::core::ErrorCode::unsupported,"Document actions are unavailable");
    // Navigation may synchronously retire the view containing this model.
    const auto keepAlive=shared_from_this();
    auto result=handler_(action);
    (void)status.set(result?std::string{}:result.error().message);
    return result;
}
void RemakeDocumentModel::sizeChanged(double w,double h,double nav,double bar,double footer,double threshold,double panel,double compactBar) {
    if (!std::isfinite(w)||!std::isfinite(h)||!std::isfinite(nav)||!std::isfinite(bar)||
        !std::isfinite(footer)||!std::isfinite(threshold)||!std::isfinite(panel)||!std::isfinite(compactBar)||
        w<=0||h<=0||nav<0||bar<0||footer<0||threshold<0||panel<0||compactBar<0) return;
    navigatorMetric_=nav;barMetric_=bar;footerMetric_=footer;thresholdMetric_=threshold;inspectorMetric_=panel;compactMetric_=compactBar;
    const bool wide=w>=threshold;
    const bool shown=wide && w>nav;
    const double available=w-(shown?nav:0);
    const bool panelShown=bool(inspector.get());
    const double panelWidth=panelShown?(wide?std::min(panel,available):available):0;
    (void)width.set(w); (void)height.set(h); (void)showNavigator.set(shown); (void)showCompactNavigator.set(!wide);
    (void)navigatorWidth.set(shown?nav:0); (void)inspectorWidth.set(panelWidth);
    (void)contentWidth.set(std::max(0.0,available-panelWidth));
    (void)bodyHeight.set(std::max(1.0,h-bar-footer-(wide?0:compactBar)));
}
void RemakeDocumentModel::showInspectorView(std::shared_ptr<ii::gui::NativeViewSource> view) {
    if (!view) (void)showInspector.set(false);
    (void)inspector.set(std::move(view));
    sizeChanged(width.get(),height.get(),navigatorMetric_,barMetric_,footerMetric_,thresholdMetric_,inspectorMetric_,compactMetric_);
    if (inspector.get()) (void)showInspector.set(true);
}
ii::core::Result<void> buildRemakeDocument(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                          std::shared_ptr<RemakeDocumentModel> model) {
    if (!model || !model->navigator || !model->compactNavigator || !model->content)
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Remake document needs its model and child views");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeDocumentBackend>([model] {return NativeRemakeDocumentBackend(model);});
    return lvui_generated::NativeRemakeDocument::build(builder,parent,[](auto &) {},nullptr,factories);
}
} // namespace dreamscapes::native
