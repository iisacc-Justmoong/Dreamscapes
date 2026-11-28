#include "NativeRemakeStart.h"
#include "NativeRemakeStart.generated.h"
#include <LVUI>
#include <algorithm>
#include <cmath>

namespace dreamscapes::native {
namespace {
constexpr std::string_view iconAddress="asset://dreamscapes/remake-empty-canvas.svg";
// Decodes only the exact, caller-owned Figma icon; it has no filesystem access.
class EmptyCanvasIcon final : public lvui::native::ImageResolver<ii::gui::RasterImage> {
  public:
    explicit EmptyCanvasIcon(std::shared_ptr<const std::string> source) : source_(std::move(source)) {}
    std::shared_ptr<const ii::gui::RasterImage> image(std::string_view address,std::uint32_t width,
                                                     std::uint32_t height) const override {
        if (address!=iconAddress || width==0 || height==0) return {};
        auto result=ii::gui::CachedSvgDecoder::decode(source_,*source_,std::max(width,height));
        return result ? *result : nullptr;
    }
  private:
    std::shared_ptr<const std::string> source_;
};
}
ii::core::Result<void> RemakeStartModel::dispatch(RemakeStartAction action) {
    if (!handler_) {
        (void)status.set("Document actions are unavailable");
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Document actions are unavailable");
    }
    auto result=handler_(action);
    (void)status.set(result ? std::string{} : result.error().message);
    return result;
}
void RemakeStartModel::sizeChanged(double w,double h,double navigator,double inspector,double card,double threshold) {
    if (!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0||!std::isfinite(navigator)||
        !std::isfinite(inspector)||!std::isfinite(card)||!std::isfinite(threshold)||
        navigator<0||inspector<0||card<0||threshold<0) return;
    const bool sides=w>=threshold && w>navigator+inspector;
    (void)width.set(w); (void)height.set(h); (void)showSidebars.set(sides);
    (void)navigatorWidth.set(sides?navigator:0); (void)inspectorWidth.set(sides?inspector:0);
    (void)cardWidth.set(std::min(card,std::max(0.0,w-(sides?navigator+inspector:0.0))));
}
ii::core::Result<void> buildRemakeStart(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                       std::shared_ptr<RemakeStartModel> model,std::string svg) {
    if (!model || svg.empty()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Remake start requires its model and icon");
    auto source=std::make_shared<const std::string>(std::move(svg));
    if (auto decoded=ii::gui::CachedSvgDecoder::decode(source,*source,18); !decoded) return std::unexpected(decoded.error());
    auto resolver=std::make_shared<EmptyCanvasIcon>(std::move(source));
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeStartBackend>([model] {return NativeRemakeStartBackend(model);});
    return lvui_generated::NativeRemakeStart::build(builder,parent,[resolver](auto &scope) {
        (void)scope.image_services->resolver.set(resolver);
    },nullptr,factories);
}
} // namespace dreamscapes::native
