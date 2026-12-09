#include "Dreamscapes/Native/NativeApplicationCommand.h"
#include "Dreamscapes/Native/NativeHelloWorld.h"
#include "iiGUI/WidgetState.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
void good(ii::core::Result<void> value) { if (!value) throw std::runtime_error(value.error().message); }
template<class T> T take(ii::core::Result<T> value) {
    if (!value) throw std::runtime_error(value.error().message);
    return std::move(*value);
}
}

int main() {
    using namespace dreamscapes::native;
    try {
        const std::string_view command[]{"--hello-world"};
        const auto result=applicationCommand(command);
        check(result && result->code==0 && result->helloWorld, "Hello World command was not selected");
        const std::string_view badCommand[]{"--hello-world", "extra"};
        check(applicationCommand(badCommand)->code==2, "Hello World accepted unexpected arguments");
        const std::string_view help[]{"--help"};
        check(applicationCommand(help)->text.find("--hello-world")!=std::string::npos, "Help omitted Hello World");

        auto model=std::make_shared<HelloWorldModel>("Hello World");
        model->sizeChanged(640,420);
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task) { task(); });
        auto root=take(state->content_host({}, "root", {640,420}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder) { return buildHelloWorld(builder,{},model); }));
        (void)take(state->drawing_snapshot({640,420}));
        auto label=take(root.content_item("helloMessage"));
        auto snapshot=take(label.snapshot());
        check(snapshot.text=="Hello World", "LVUI message does not match the view model");
        check(std::abs(snapshot.bounds.x + snapshot.bounds.width/2 - 320)<2 &&
              std::abs(snapshot.bounds.y + snapshot.bounds.height/2 - 210)<2,
              "LVUI message is not centered in the window");
        check(model->message.set("Updated"), "View model did not accept the updated message");
        check(take(label.snapshot()).text=="Updated", "LVUI message did not follow the view model");
        state->close();

        // NativeApplicationWindow mounts the view directly, then reports the
        // actual viewport. This must work without an enclosing content host.
        auto directModel=std::make_shared<HelloWorldModel>("Hello World");
        auto direct=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task) { task(); });
        good(direct->construct([&](ii::gui::WidgetBuilder &builder) { return buildHelloWorld(builder,{},directModel); }));
        directModel->sizeChanged(640,420);
        (void)take(direct->drawing_snapshot({640,420}));
        const auto directLabel=take(take(direct->find("helloMessage")).snapshot());
        check(std::abs(directLabel.bounds.x + directLabel.bounds.width/2 - 320)<2 &&
              std::abs(directLabel.bounds.y + directLabel.bounds.height/2 - 210)<2,
              "Directly mounted Hello World is not centered after the host reports its size");
        direct->close();
    } catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
