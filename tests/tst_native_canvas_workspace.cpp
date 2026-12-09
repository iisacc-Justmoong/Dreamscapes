#include "Dreamscapes/Views/Home/NativeCanvasWorkspace.h"
#include "Dreamscapes/Views/Home/NativeCanvasWorkspaceView.h"
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include "NativeAssets.h"
#if defined(DREAMSCAPES_CANVAS_WIDGET_TEST)
#include <iiGUI/WidgetState.h>
#endif
#include <iostream>
#include <optional>
#include <stdexcept>

void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
int main() {
    try {
        using namespace dreamscapes;
        auto model=canvas::WorkspaceModel::create(native::canvasCatalog);
#if defined(DREAMSCAPES_CANVAS_WIDGET_TEST)
        auto tree=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto host=tree->content_host({},"host",{1280,800}); check(bool(host),"canvas host failed");
        good(host->set_content([&](auto &builder){return canvas::buildWorkspace(builder,{},model);}));
        check(bool(tree->drawing_snapshot({1280,800})),"canvas view failed to draw");
        auto nodes=tree->snapshots();check(bool(nodes),"canvas widget snapshot failed");
        std::optional<ii::gui::Rect> categories,custom;
        for(const auto &node:*nodes){
            if(node.id.ends_with("/canvasCategories")) categories=node.bounds;
            if(node.id.ends_with("/canvasCustomDimensions")) custom=node.bounds;
        }
        check(categories&&custom&&custom->y>=categories->y+categories->height,
              "custom dimensions must follow the category list");
        tree->close();
#endif
        check(!model->categories.get().empty() && !model->presets.get().empty(),"original canvas catalogue was not loaded");
        good(model->search("X"));
        check(!model->presets.get().empty(),"search did not preserve the X platform name");
        good(model->customSize());
        const auto listRevision=model->presets.revision();
        good(model->edit("draftWidth","800")); good(model->edit("draftHeight","600"));
        check(model->presets.revision()==listRevision,"editing dimensions rebuilt the unchanged preset list");
        check(model->valid.get(),"valid canvas dimensions were rejected");
        good(model->edit("draftWidth","-1"));
        check(!model->valid.get(),"negative canvas dimension was accepted");
        good(model->edit("draftWidth","800"));
        good(model->changeUnit("in")); good(model->changeUnit("px"));
        check(model->widthText.get()=="800" && model->heightText.get()=="600",
              "canvas unit conversion did not preserve pixel dimensions");
        int calls=0;
        model->setCreateHandler([&](vm::Value specification)->ii::core::Result<void> {
            ++calls;
            check(vm::number(vm::get(specification,"pixelWidth"))==800 &&
                  vm::number(vm::get(specification,"pixelHeight"))==600,"incorrect canvas dimensions");
            return {};
        });
        good(model->createCanvas()); check(calls==1,"valid canvas was not delivered");
        good(model->edit("draftHeight","invalid")); check(!model->createCanvas() && calls==1,"invalid canvas reached the handler");
        auto document=native::DocumentSession::create();
        iiSharedCanvas::Document value; value.extent={8,6};
        good(document->attach(value,"New",true));
        check(document->dirty.get(),"new unsaved document was treated as persisted");
    } catch (const std::exception &error) {std::cerr << error.what() << '\n'; return 1;}
}
