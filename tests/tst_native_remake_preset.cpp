#include "Dreamscapes/Native/NativeRemakePreset.h"
#include "iiGUI/WidgetState.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
template<class T> T take(ii::core::Result<T> value) {if (!value) throw std::runtime_error(value.error().message); return std::move(*value);}
}
int main(int argc,char **argv) {
    using namespace dreamscapes;
    try {
        check(argc==2,"Canvas catalog path is required");
        std::ifstream file(argv[1],std::ios::binary); std::string catalog{std::istreambuf_iterator<char>(file),{}};
        check(!catalog.empty(),"Canvas catalog is missing");
        auto workspace=canvas::WorkspaceModel::create(catalog);
        int created=0,canceled=0;
        workspace->setCreateHandler([&](vm::Value specification) -> ii::core::Result<void> {
            check(vm::number(vm::get(specification,"pixelWidth"))==800 &&
                  vm::number(vm::get(specification,"pixelHeight"))==600,"Custom dimensions were not passed to the handler");
            ++created; return {};
        });
        auto model=native::RemakePresetModel::create(workspace,[&]{++canceled;});
        check(!model->categoryName.get().empty(),"Initial preset category is missing");
        good(workspace->chooseCategory(1));
        check(model->categoryName.get()==workspace->categories.get()[1]->name,"Category label did not follow selection");
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto root=take(state->content_host({},"root",{328,700}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return native::buildRemakePreset(builder,{},model);}));
        (void)take(state->drawing_snapshot({328,700}));
        auto find=[&](std::string_view id) {
            for (const auto &node:take(state->snapshots()))
                if (node.id==id || node.id.ends_with(std::string("/")+std::string(id))) return take(state->find(node.id));
            throw std::runtime_error("Missing widget "+std::string(id));
        };
        check(take(find("remakePresetTitle").snapshot()).text=="Add artboard", "Figma preset panel is missing");
        good(workspace->search("no matching artboard preset 19e29"));
        (void)take(state->drawing_snapshot({328,700}));
        check(!model->hasResults.get() && !take(find("remakePresetButton").snapshot()).enabled &&
              take(find("remakePresetNoResults").snapshot()).text=="No presets match your search.",
              "An empty preset search did not display its unavailable state");
        good(workspace->search(""));
        good(workspace->customSize()); good(workspace->edit("draftWidth","800")); good(workspace->edit("draftHeight","600"));
        auto add=find("remakePresetAdd");
        check(take(add.snapshot()).enabled,"Valid artboard could not be added");
        good(add.activate()); check(created==1,"Artboard creation was not dispatched");
        good(find("remakePresetCancel").activate());
        check(canceled==1,"Cancel did not close the preset flow");
        state->close();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n'; return 1;}
}
