#include "Dreamscapes/Native/NativeRemakeProperties.h"
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
#include "iiGUI/WidgetState.h"
#endif
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}
int main(){
    using namespace dreamscapes::native;using namespace iiSharedCanvas;
    try {
        auto document=DocumentSession::create();Document source;source.extent={200,100};
        source.artboards={Artboard{"a","Coast",{{0,0},{50,40}}},Artboard{"b","Story",{{60,0},{30,60}}}};
        good(document->attach(source,"Properties.iisc"));int closed=0;
        auto model=RemakePropertiesModel::create(document,[&]{++closed;});
        check(model->name.get()=="Coast" && model->widthText.get()=="50" && model->heightText.get()=="40" &&
              model->layerCount.get()=="0" && !model->canApply.get(),"Properties did not project the selected artboard");
        model->editName("Cover");model->editX("7");model->editY("8");model->editWidth("0");
        const auto before=document->snapshot();check(!model->apply() && document->snapshot()==before,
            "Invalid properties changed the document");
        model->editWidth("35");model->editHeight("25");model->editBackground("80402010");model->setVisible(false);
        good(document->renameArtboard("b","Another board"));good(model->apply());
        const auto *board=findArtboard(*document->snapshot(),"a");
        check(board && board->name=="Cover" && board->region==CanvasRegion{{7,8},{35,25}} &&
              board->backgroundArgb==0x80402010 && !board->visible &&
              findArtboard(*document->snapshot(),"b")->name=="Another board" && before->artboards[0].name=="Coast",
              "Properties failed to preserve other board changes or previous snapshots");
        model->editName("Draft A");good(document->selectArtboard("b"));model->editName("Draft B");
        good(document->selectArtboard("a"));check(model->name.get()=="Draft A", "Switching boards lost an unapplied draft");
        good(document->renameArtboard("a","External change"));const auto changed=document->snapshot();
        check(!model->apply() && document->snapshot()==changed && model->name.get()=="Draft A",
              "A conflicting property edit overwrote another change or lost its draft");
        model->reset();check(model->name.get()=="External change" && !model->canApply.get(),
              "Reset did not recover the current values after a conflict");
        good(document->attach(source,"New.iisc"));
        check(model->name.get()=="Coast" && !model->canApply.get(),"Replacement document retained a stale draft");
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto root=take(state->content_host({},"root",{328,720}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return buildRemakeProperties(builder,{},model);}));
        (void)take(state->drawing_snapshot({328,720}));
        auto find=[&](std::string_view id){for(const auto &node:take(state->snapshots()))
            if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
            throw std::runtime_error("Missing artboard property control "+std::string(id));};
        check(take(find("remakePropertiesTitle").snapshot()).text=="Artboard properties", "Figma properties panel is missing");
        model->editX("12");good(find("remakePropertiesApply").activate());
        check(findArtboard(*document->snapshot(),"a")->region.origin.x==12,"Properties control did not apply its draft");
        good(find("remakePropertiesClose").activate());check(closed==1,"Closing properties did not reach its owner");
        state->close();
#endif
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
