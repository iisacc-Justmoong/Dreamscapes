#include "Dreamscapes/Native/NativeRemakeNavigator.h"
#include "iiGUI/WidgetState.h"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> result) {if (!result) throw std::runtime_error(result.error().message);}
template<class T> T take(ii::core::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
}
int main() {
    using namespace dreamscapes::native;
    using namespace ii::gui;
    try {
        std::string selected;
        std::shared_ptr<RemakeNavigatorModel> model;
        model=std::make_shared<RemakeNavigatorModel>([&](std::string token) -> ii::core::Result<void> {
            selected=std::move(token);
            model->update({{"first","Coast","1920 × 1080",selected=="first"},
                           {"second","Story","1080 × 1920",selected=="second"}});
            return {};
        });
        model->update({{"first","Coast","1920 × 1080",true},{"second","Story","1080 × 1920",false}});
        auto state=std::make_shared<detail::WidgetState>([](ii::runtime::Task task){task();});
        auto root=take(state->content_host({},"root",{236,600}));
        good(root.set_content([&](WidgetBuilder &builder){return buildRemakeNavigator(builder,{},model);}));
        (void)take(state->drawing_snapshot({236,600}));
        auto list=take(root.content_item("remakeArtboards"));
        (void)take(take(root.content_item("remakeArtboards/viewport")).snapshot());
        const auto keys=take(list.keyed_content_keys());
        if (keys.size()!=2) {
            std::string detail="Expected two visible artboards, found "+std::to_string(keys.size());
            for (const auto &node:take(state->snapshots()))
                if (node.id.find("remake")!=std::string::npos)
                    detail+="; "+node.id+" "+std::to_string(node.bounds.width)+"x"+std::to_string(node.bounds.height);
            throw std::runtime_error(detail);
        }
        check(take(take(list.keyed_content_item("first","remakeArtboardName")).snapshot()).text=="Coast",
              "Artboard name was not rendered from the document");
        check(take(take(list.keyed_content_item("second","remakeArtboardSize")).snapshot()).text=="1080 × 1920",
              "Artboard dimensions were not rendered from the document");
        auto second=take(list.keyed_content_item("second","remakeArtboardRow"));
        const auto bounds=take(second.snapshot()).bounds;
        good(state->input({.kind=WidgetInputKind::pointer_down,.x=bounds.x+10,.y=bounds.y+10,.buttons=1}));
        good(state->input({.kind=WidgetInputKind::pointer_up,.x=bounds.x+10,.y=bounds.y+10}));
        check(selected=="second","Clicking an artboard did not dispatch its stable identifier");
        good(list.focus());
        good(state->input({.kind=WidgetInputKind::key_down,.key=WidgetKey::up}));
        check(selected=="first","Keyboard navigation did not select the preceding artboard");
        auto add=take(root.content_item("remakeAddArtboard"));
        check(!take(add.snapshot()).enabled,"Unavailable artboard creation was presented as active");
        state->close();

        int requests=0;
        auto ready=std::make_shared<RemakeNavigatorModel>([](std::string) -> ii::core::Result<void> {return {};},
            [&]() -> ii::core::Result<void> {++requests; return {};});
        auto next=std::make_shared<detail::WidgetState>([](ii::runtime::Task task){task();});
        auto host=take(next->content_host({},"host",{236,600}));
        good(host.set_content([&](WidgetBuilder &builder){return buildRemakeNavigator(builder,{},ready);}));
        (void)take(next->drawing_snapshot({236,600}));
        auto enabled=take(host.content_item("remakeAddArtboard"));
        check(take(enabled.snapshot()).enabled,"Available artboard creation was not exposed");
        good(enabled.activate());
        check(requests==1,"Add artboard did not dispatch the injected action");
        next->close();
        std::string renamedId,renamedValue,movedId;std::size_t movedIndex=99;
        auto editing=std::make_shared<RemakeNavigatorModel>([](std::string) -> ii::core::Result<void> {return {};},
            RemakeNavigatorModel::AddHandler{},
            [&](std::string id,std::string value) -> ii::core::Result<void> {renamedId=std::move(id);renamedValue=std::move(value);return {};},
            [&](std::string id,std::size_t index) -> ii::core::Result<void> {movedId=std::move(id);movedIndex=index;return {};});
        editing->update({{"first","Coast","10 × 10",false},{"second","Story","10 × 10",true}});
        check(editing->draftName.get()=="Story" && editing->canMoveUp.get() && !editing->canMoveDown.get(),
              "Navigator did not project the selected artboard editing state");
        editing->editName("New story");good(editing->requestRename());good(editing->moveSelected(-1));
        check(renamedId=="second" && renamedValue=="New story" && movedId=="second" && movedIndex==0 &&
              !editing->moveSelected(1),"Navigator did not dispatch valid selected-artboard edits");
        auto editableState=std::make_shared<detail::WidgetState>([](ii::runtime::Task task){task();});
        auto editableHost=take(editableState->content_host({},"editable",{236,700}));
        good(editableHost.set_content([&](WidgetBuilder &builder){return buildRemakeNavigator(builder,{},editing);}));
        (void)take(editableState->drawing_snapshot({236,700}));
        good(take(editableHost.content_item("remakeMoveArtboardUp")).activate());
        check(movedIndex==0,"The artboard reorder control did not reach its model");
        editableState->close();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n'; return 1;}
}
