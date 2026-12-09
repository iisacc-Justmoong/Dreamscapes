#include "Dreamscapes/Views/Editor/NativeEditorWorkspaceView.h"
#include "Dreamscapes/Views/Editor/NativeEffectsInspector.h"
#include "NativeAssets.h"
#include <iiGUI/WidgetState.h>
#include <iostream>
#include <stdexcept>
#include <vector>

class ManualExecutor final : public iiSharedCanvas::FrameRenderExecutor {
public:
    void post(std::function<void()> task) override {tasks.push_back(std::move(task));}
    std::size_t maxConcurrency() const noexcept override {return 1;}
    std::vector<std::function<void()>> tasks;
};
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
ii::gui::Widget find(const std::shared_ptr<ii::gui::detail::WidgetState> &state,std::string_view id) {
    for(const auto &node:take(state->snapshots()))
        if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
    throw std::runtime_error("Missing Gaussian blur control "+std::string(id));
}
int main(){
    try {
        using namespace dreamscapes;using namespace iiSharedCanvas;
        ii::runtime::EventLoop loop;auto worker=std::make_shared<ManualExecutor>();
        auto document=native::DocumentSession::create();Document canvas;canvas.extent={10,4};
        canvas.artboards={Artboard{"a","Coast",{{0,0},{4,4}}},Artboard{"b","Second",{{6,0},{4,4}}}};
        auto pixels=makeRasterLayer(4,4,0xff000000);pixels.pixels[5]=0xffffffff;
        canvas.assets.emplace_back(RasterAsset{"shared",pixels});
        LayerProperties a{"first","First"};a.artboardId="a";
        LayerProperties b{"second","Second"};b.artboardId="b";
        canvas.layers.emplace_back(StaticBitmapLayer{a,StaticSource{"shared"}});
        canvas.layers.emplace_back(StaticBitmapLayer{b,StaticSource{"shared"}});
        good(document->attach(canvas,"Coastal stories.iisc"));good(document->selectLayer("first"));
        auto workspace=editor::WorkspaceModel::create(document);
        auto presenter=editor::FramePresenter::create(document,loop,worker);
        auto effects=editor::EffectsInspectorModel::create(document,loop,worker,native::toolCatalog,native::remakeEffectsCatalog);
        workspace->setFramePresenter(presenter);workspace->setEffectsPanel(effects);workspace->setVisible(true);
        ii::gui::detail::WidgetFrameHooks hooks;hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *>{return &loop;};
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        auto root=take(state->content_host({},"root",{1200,900}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return editor::buildWorkspace(builder,{},workspace);}));
        auto drain=[&]{for(int i=0;!worker->tasks.empty();++i){if(i>100)throw std::runtime_error("Worker did not settle");
            auto task=std::move(worker->tasks.front());worker->tasks.erase(worker->tasks.begin());task();(void)loop.poll();}};
        drain();(void)take(state->drawing_snapshot({1200,900}));good(find(state,"editorEffectsTool").activate());
        (void)take(state->drawing_snapshot({1200,900}));
        check(workspace->activePanel.get()=="effects" && take(find(state,"remakeEffectsTitle").snapshot()).text=="Effects · Gaussian Blur" &&
              effects->radius()->value.get()==1 && effects->canPreview.get(),"The Figma Gaussian inspector or its default is missing");
        const auto before=document->snapshot();
        good(find(state,"remakeEffectsPreview").activate());drain();
        check(document->snapshot()==before && !document->dirty.get() && effects->previewImage.get() &&
              workspace->renderedFrame.get()==effects->previewImage.get(),"Preview changed the document or was not displayed");
        (void)take(state->drawing_snapshot({1200,900}));good(find(state,"remakeEffectsApply").activate());drain();
        const auto after=document->snapshot();
        const auto *first=std::get_if<StaticBitmapLayer>(findLayer(*after,"first"));
        const auto *second=std::get_if<StaticBitmapLayer>(findLayer(*after,"second"));
        const auto *changed=first?findRasterAsset(*after,first->content.assetId):nullptr;
        check(first && second && changed && first->content.assetId!="shared" && second->content.assetId=="shared" &&
              changed->pixels.pixels!=pixels.pixels && findRasterAsset(*after,"shared")->pixels.pixels==pixels.pixels &&
              findRasterAsset(*before,"shared")->pixels.pixels==pixels.pixels && document->dirty.get(),
              "Applying the effect changed another board or the original shared asset");
        good(document->selectArtboard("b"));good(document->selectLayer("second"));
        (void)take(state->drawing_snapshot({1200,900}));good(find(state,"remakeEffectsPreview").activate());
        good(document->editPublication("title","Edited during preview"));drain();
        check(!effects->canApply.get() && !effects->previewImage.get(),"A stale preview could overwrite a later edit");
        state->close();workspace->setEffectsPanel({});workspace->setFramePresenter({});effects->close();presenter->close();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
