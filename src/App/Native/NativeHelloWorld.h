#pragma once

#include <iiGUI>
#include <iiSDKCore>
#include <memory>
#include <string>
#include <utility>

namespace dreamscapes::native {
// UI-thread presentation data. The creator supplies the text and owns the model;
// the LVUI backend retains it until the mounted view is retired. No I/O occurs.
class HelloWorldModel final {
  public:
    explicit HelloWorldModel(std::string text) : message(std::move(text)) {}
    // Ignore invalid dimensions and publish valid viewport sizes to the LVUI view.
    void sizeChanged(double width, double height);
    ii::core::Observable<std::string> message;
    ii::core::Observable<double> viewportWidth{1}, viewportHeight{1};
};

// Mounts only the LVUI presentation; the caller retains the provided model.
[[nodiscard]] ii::core::Result<void> buildHelloWorld(ii::gui::WidgetBuilder &, ii::gui::Widget,
                                                    std::shared_ptr<HelloWorldModel>);
// Attaches one native window to the caller-owned Core application and returns
// only after that application's native event loop has completed or failed.
[[nodiscard]] ii::core::Result<int> runHelloWorld(ii::runtime::Application &);
} // namespace dreamscapes::native

// LVUI creates this adapter on the UI thread using an explicitly injected model.
class NativeHelloWorldBackend final {
  public:
    explicit NativeHelloWorldBackend(std::shared_ptr<dreamscapes::native::HelloWorldModel> value)
        : model(std::move(value)), message(model->message), viewportWidth(model->viewportWidth),
          viewportHeight(model->viewportHeight) {}
    std::shared_ptr<dreamscapes::native::HelloWorldModel> model;
    ii::core::Observable<std::string> &message;
    ii::core::Observable<double> &viewportWidth, &viewportHeight;
};
