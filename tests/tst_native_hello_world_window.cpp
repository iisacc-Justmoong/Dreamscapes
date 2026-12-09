#include "Dreamscapes/Native/NativeApplicationWindow.h"
#include "Dreamscapes/Native/NativeHelloWorld.h"
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace std::chrono_literals;
    using namespace dreamscapes::native;
    try {
        ii::runtime::Application application;
        auto model=std::make_shared<HelloWorldModel>("Hello World");
        std::shared_ptr<NativeApplicationWindow> window;
        std::string failure;
        ii::gui::HostOptions options;
        const auto expected=options.size;
        window=NativeApplicationWindow::create(std::move(options),
            [model](ii::runtime::EventLoop &) -> ii::core::Result<NativeApplicationWindow::Content> {
                return NativeApplicationWindow::Content{
                    .build=[model](ii::gui::WidgetBuilder &builder) {return buildHelloWorld(builder,{},model);},
                    .resources=model,
                    .resize=[model](ii::gui::Size size) -> ii::core::Result<void> {
                        model->sizeChanged(size.width,size.height); return {};
                    }};
            }, {.ready=[&] {
                if (!application.event_loop().after(250ms,[&] {
                    auto mount=window->widgets();
                    if (!mount) failure="Native window has no mounted view";
                    else {
                        auto label=mount->find("helloMessage");
                        if (!label) failure=label.error().message;
                        else if (auto snapshot=label->snapshot(); !snapshot) failure=snapshot.error().message;
                        else {
                            const auto bounds=snapshot->bounds;
                            if (std::abs(bounds.x+bounds.width/2-expected.width/2)>2 ||
                                std::abs(bounds.y+bounds.height/2-expected.height/2)>2)
                                failure="Native Hello World is not centered: viewport="+
                                    std::to_string(model->viewportWidth.get())+"x"+
                                    std::to_string(model->viewportHeight.get())+" label="+
                                    std::to_string(bounds.x)+","+std::to_string(bounds.y);
                        }
                    }
                    (void)window->close();
                })) throw std::runtime_error("Cannot schedule window inspection");
            }});
        if (auto attached=window->attach(application); !attached) throw std::runtime_error(attached.error().message);
        if (auto result=application.exec(); !result) throw std::runtime_error(result.error().message);
        if (!failure.empty()) throw std::runtime_error(failure);
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n'; return 1;}
}
