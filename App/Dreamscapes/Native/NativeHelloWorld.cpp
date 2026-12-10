#include "NativeHelloWorld.h"
#include "NativeApplicationWindow.h"
#include "NativeHelloWorld.generated.h"
#include <LVUI>
#include <cmath>
#include <optional>

namespace dreamscapes::native {
void HelloWorldModel::sizeChanged(double width, double height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width<0 || height<0) return;
    (void)viewportWidth.set(width);
    (void)viewportHeight.set(height);
}

ii::core::Result<void> buildHelloWorld(ii::gui::WidgetBuilder &builder, ii::gui::Widget parent,
                                      std::shared_ptr<HelloWorldModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument, "Hello World needs a view model");
    auto factories=lvui::native::BackendFactories{}.with<NativeHelloWorldBackend>([model] {
        return NativeHelloWorldBackend(model);
    });
    return lvui_generated::NativeHelloWorld::build(builder,parent,[](auto &) {},nullptr,factories);
}

ii::core::Result<int> runHelloWorld(ii::runtime::Application &application) {
    auto model=std::make_shared<HelloWorldModel>("Hello World");
    auto failure=std::make_shared<std::optional<ii::core::Error>>();
    ii::gui::HostOptions options;
    options.title="Dreamscapes";
    auto window=NativeApplicationWindow::create(std::move(options),
        [model](ii::runtime::EventLoop &) -> ii::core::Result<NativeApplicationWindow::Content> {
            return NativeApplicationWindow::Content{
                .build=[model](ii::gui::WidgetBuilder &builder) {return buildHelloWorld(builder,{},model);},
                .resources=model,
                .resize=[model](ii::gui::Size size) -> ii::core::Result<void> {
                    model->sizeChanged(size.width,size.height);
                    return {};
                }};
        }, {.failed=[failure](const ii::core::Error &error) {*failure=error;}});
    if (auto attached=window->attach(application); !attached) return std::unexpected(attached.error());
    auto result=application.exec();
    if (!result) return std::unexpected(result.error());
    if (*failure) return std::unexpected(**failure);
    return *result;
}
} // namespace dreamscapes::native
