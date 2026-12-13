#include "Dreamscapes/Native/NativeApplicationShell.h"
#include "Dreamscapes/Native/NativeApplicationShellView.h"
#include "Dreamscapes/Native/NativeRemakeGeneration.h"
#include "NativeAssets.h"
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
#include "iiGUI/WidgetState.h"
#endif
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}
int main(){
    using namespace dreamscapes;using namespace iiSharedCanvas;
    try {
        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto shell=native::NativeApplicationShell::create(native::queueReadySvg);
        good(shell->setGenerationModelCatalog({{"image-a","Image A",true,false}}));
        generation::QueueRequest observed;
        good(shell->connectGenerationQueue(loop,[&](auto task){tasks.push_back(std::move(task));return true;},
            [&](const auto &request,const auto &,const auto &,const auto &){observed=request;return generation::QueueCompletion{generation::QueueState::Completed,{}};},true,false));
        Document document;document.extent={1600,512};
        document.artboards={Artboard{"first","First",{{0,0},{768,512}}},
                            Artboard{"second","Second",{{800,0},{512,512}}}};
        good(shell->documentSession()->attach(document,"target.iisc"));
        const auto snapshot=shell->documentSession()->snapshot();const auto generation=shell->documentSession()->documentGeneration.get();
        vm::Value parameters(vm::Object{{"model",vm::Value("image-a")},{"prompt",vm::Value("A landscape")},
                                        {"width",vm::Value(1024)},{"height",vm::Value(1024)}});
        const auto job=take(shell->submitArtboardGeneration(false,parameters));
        check(job->request.artboardTarget && job->request.artboardTarget->documentGeneration==generation &&
              job->request.artboardTarget->artboardId=="first" && vm::number(vm::get(job->request.parameters,"width"))==768 &&
              vm::number(vm::get(job->request.parameters,"height"))==512 && shell->atHome.get(),
              "generation did not capture the selected artboard and output extent");
        good(shell->documentSession()->selectArtboard("second"));
        check(tasks.size()==1 && shell->documentSession()->snapshot()==snapshot,"submission or selection changed the document");
        auto task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();
        check(observed.artboardTarget && observed.artboardTarget->artboardId=="first" &&
              observed.artboardTarget->documentGeneration==generation && shell->documentSession()->snapshot()==snapshot,
              "switching artboards redirected or applied an in-flight generation");
        auto draft=shell->generation(false);
        good(draft->selectModelAt(0));good(draft->edit("prompt","A second scene"));
        // Global generation is independent even while a different artboard is
        // selected; only the editor's explicit action captures a target.
        good(shell->navigate("image"));
        good(draft->edit("width","1024"));good(draft->edit("height","1024"));
        good(draft->submit());
        const auto independent=shell->generationQueue()->jobs.get().back();
        check(!independent->request.artboardTarget &&
              vm::number(vm::get(independent->request.parameters,"width"))==1024 &&
              vm::number(vm::get(independent->request.parameters,"height"))==1024 &&
              shell->documentSession()->snapshot()==snapshot,
              "Global generation inherited the open document's selected artboard");
        check(tasks.size()==1,"Independent generation did not enter the worker queue");
        task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();
        good(shell->navigate("home"));
        int closed=0,reviewed=0;
        auto panel=native::RemakeGenerationModel::create(shell->documentSession(),draft,
            [shell](vm::Value values){return shell->submitArtboardGeneration(false,std::move(values));},
            [&]{++reviewed;},[&]{++closed;});
        check(panel->target.get().find("Second")!=std::string::npos && panel->canGenerate.get(),
              "Generation panel did not bind the active board and draft");
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task value){value();});
        auto root=take(state->content_host({},"root",{328,720}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return native::buildRemakeGeneration(builder,{},panel);}));
        (void)take(state->drawing_snapshot({328,720}));
        auto find=[&](std::string_view id){for(const auto &node:take(state->snapshots()))
            if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
            throw std::runtime_error("Missing generation control "+std::string(id));};
        check(take(find("remakeGenerationTitle").snapshot()).text=="Local image generation", "Figma generation panel is missing");
        good(find("remakeGenerationSubmit").activate());
        check(tasks.size()==1 && panel->status.get().find("Second")!=std::string::npos,
              "Generation panel did not enqueue the selected board");
        good(find("remakeGenerationReview").activate());good(find("remakeGenerationClose").activate());
        check(reviewed==1 && closed==1,"Generation panel actions did not reach their owner");
        state->close();
        good(shell->navigate("editor"));
        auto appState=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task value){value();});
        auto appRoot=take(appState->content_host({},"app",{1400,900}));
        auto mounted=appRoot.set_content([&](ii::gui::WidgetBuilder &builder){return native::buildNativeRemakeApplicationShell(builder,{},shell);});
        if(!mounted)throw std::runtime_error("Application mount: "+mounted.error().message);
        auto appFind=[&](std::string_view id){(void)take(appState->drawing_snapshot({1400,900}));
            for(const auto &node:take(appState->snapshots()))
                if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(appState->find(node.id));
            throw std::runtime_error("Missing application control "+std::string(id));};
        auto imageOpened=appFind("remakeDocumentImage").activate();
        if(!imageOpened)throw std::runtime_error("Opening image panel: "+imageOpened.error().message);
        check(take(appFind("remakeGenerationTitle").snapshot()).text=="Local image generation",
              "The document image action did not mount its generation panel");
        auto videoOpened=appFind("remakeDocumentVideo").activate();
        if(!videoOpened)throw std::runtime_error("Opening video panel: "+videoOpened.error().message);
        check(take(appFind("remakeGenerationTitle").snapshot()).text=="Local video generation",
              "The document video action did not mount its generation panel");
        good(appFind("remakeArtboardProperties").activate());
        check(take(appFind("remakePropertiesTitle").snapshot()).text=="Artboard properties",
              "The navigator did not mount the selected artboard's properties");
        good(appFind("remakeDocumentHome").activate());
        check(shell->atHome.get(),"Home navigation did not retire the document shell");
        appState->close();

        // The shipping route mounts the precision editor directly while
        // keeping its existing artboard and generation controllers usable.
        good(shell->navigate("editor"));
        ii::gui::detail::WidgetFrameHooks shippingHooks;
        shippingHooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        auto shippingState=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task value){value();},
            ii::gui::WidgetAppearance{},shippingHooks);
        auto shippingRoot=take(shippingState->content_host({},"shipping",{1400,900}));
        good(shippingRoot.set_content([&](ii::gui::WidgetBuilder &builder){return native::buildNativeDreamscapesShell(builder,{},shell);}));
        auto shippingFind=[&](std::string_view id){(void)take(shippingState->drawing_snapshot({1400,900}));
            for(const auto &node:take(shippingState->snapshots()))
                if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(shippingState->find(node.id));
            throw std::runtime_error("Missing shipping editor control "+std::string(id));};
        check(take(shippingFind("editorElementsTool").snapshot()).visible && shell->editorWorkspace()->elementsPanelActive.get(),
              "The shipping route did not mount the precision editor");
        const auto draftAction=take(shippingFind("editorSocietyDraft").snapshot());
        check(draftAction.visible && draftAction.enabled && draftAction.text=="Society draft",
              "The shipping editor did not expose the Society draft accurately");
        for(const auto &node:take(shippingState->snapshots()))
            check(!node.visible || !node.id.ends_with("/editorPublish"),
                  "The shipping editor exposed the retired social publishing entry");
        good(shippingFind("editorGenerateTool").activate());
        check(take(shippingFind("remakeGenerationTitle").snapshot()).text=="Local image generation",
              "The precision editor lost its image generation inspector");
        good(shippingFind("remakeGenerationClose").activate());
        check(shell->editorWorkspace()->elementsPanelActive.get(),"Closing generation did not return to the editor");
        good(shippingFind("editorArtboards").activate());
        good(shippingFind("remakeArtboardProperties").activate());
        check(take(shippingFind("remakePropertiesTitle").snapshot()).text=="Artboard properties",
              "The precision editor lost the artboard navigator");
        good(shippingFind("editorGenerateVideo").activate());
        check(take(shippingFind("remakeGenerationTitle").snapshot()).text=="Local video generation",
              "The precision editor lost its video generation inspector");
        good(shippingFind("editorSocietyDraft").activate());
        check(take(shippingFind("societyCommunityStatus").snapshot()).text.find("not connected")!=std::string::npos &&
              !shell->publishingWorkspace()->canPublish.get() && !shell->publishingWorkspace()->publish(),
              "The shipping Society draft misrepresented an unavailable community service");
        check(take(shippingFind("publishSaveDraft").snapshot()).visible,
              "The shipping Society draft lost its local save action");
        for(const auto &node:take(shippingState->snapshots()))
            check(!node.visible || (!node.id.ends_with("/societyPublish") && !node.id.ends_with("/publishToBuffer") &&
                  !node.id.ends_with("/publishStepTargets") && !node.id.ends_with("/publishAction")),
                  "The shipping Society draft exposed an unavailable publishing control");
        good(shell->navigate("editor"));
        good(shippingFind("editorHome").activate());
        if (!shell->atHome.get() || shell->editorWorkspace()->hostAvailable.get())
            throw std::runtime_error("Leaving precision editor: home="+std::to_string(shell->atHome.get())+
                " host="+std::to_string(shell->editorWorkspace()->hostAvailable.get())+
                " status="+shell->editorWorkspace()->fileMessage.get());
        shippingState->close();
#endif
        shell->disconnectGenerationQueue();
        check(!shell->submitArtboardGeneration(false,parameters),"generation was accepted without a provider");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
