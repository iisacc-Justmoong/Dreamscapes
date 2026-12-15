#include "Dreamscapes/Native/NativeApplicationShell.h"
#include "Dreamscapes/Native/NativeApplicationShellView.h"
#include "Dreamscapes/Native/NativeArtboardExport.h"
#include "Dreamscapes/Native/NativeRemakeVideoReview.h"
#include "NativeAssets.h"
#include "iiGUI/WidgetState.h"
#include <iiFileProvider>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}

// Exercises the Figma generation-to-review-to-timeline path in an offscreen
// widget tree. The worker and generated video are isolated test resources.
int main(){
    using namespace dreamscapes;using namespace dreamscapes::native;using namespace iiSharedCanvas;
    try {
        iiFileProvider::native::TemporaryDirectory temporary(std::filesystem::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(temporary.isValid(),"Cannot create video fixture");
        Document original;original.extent={64,64};original.timeline={{12,1},1};
        original.artboards={Artboard{"video","Movie",{{0,0},{64,64}},0xffcc3300,true}};
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;
        const auto encoded=take(renderArtboardExports(original,0,{"video"},options));
        const auto path=temporary.path()/"clip.mp4";
        const auto secondPath=temporary.path()/"alternate.mp4";
        const auto &bytes=encoded.front().bytes;
        iiFileProvider::native::File::write(path,std::string(reinterpret_cast<const char *>(bytes.data()),bytes.size()));
        iiFileProvider::native::File::write(secondPath,std::string(reinterpret_cast<const char *>(bytes.data()),bytes.size()));
        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto shell=NativeApplicationShell::create(queueReadySvg);
        good(shell->connectCanvasFiles(loop,[&](auto task){tasks.push_back(std::move(task));return true;}));
        good(shell->setGenerationModelCatalog({{"video-a","Video A",false,true}}));
        good(shell->connectGenerationQueue(loop,[&](auto task){tasks.push_back(std::move(task));return true;},
            [&](const auto &,const auto &,const auto &,const auto &emit){
                emit(vm::Value(vm::Object{{"path",vm::Value(path.string())},{"mediaType",vm::Value("Video")}}));
                emit(vm::Value(vm::Object{{"path",vm::Value(secondPath.string())},{"mediaType",vm::Value("Video")}}));
                return generation::QueueCompletion{generation::QueueState::Completed,{}};
            },false,true));
        auto run=[&]{check(tasks.size()==1,"Expected one worker task");auto task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();};
        Document document;document.extent={160,64};document.timeline={{24,1},4};
        document.artboards={Artboard{"a","First",{{0,0},{64,64}}},Artboard{"b","Second",{{80,0},{64,64}}}};
        good(shell->documentSession()->attach(document,"review.iisc"));good(shell->documentSession()->seek(2));
        good(shell->navigate("editor"));
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto host=take(state->content_host({},"app",{1400,900}));
        good(host.set_content([&](ii::gui::WidgetBuilder &builder){return buildNativeRemakeApplicationShell(builder,{},shell);}));
        auto find=[&](std::string_view id){(void)take(state->drawing_snapshot({1400,900}));
            for(const auto &node:take(state->snapshots()))
                if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
            throw std::runtime_error("Missing review control "+std::string(id));};
        good(find("remakeDocumentVideo").activate());
        auto draft=shell->generation(true);good(draft->selectModelAt(0));good(draft->edit("prompt","An ocean scene"));
        good(find("remakeGenerationSubmit").activate());
        good(shell->documentSession()->selectArtboard("b"));
        good(find("remakeGenerationReview").activate());
        check(take(find("remakeVideoReviewTitle").snapshot()).text=="Review video","Video review did not open in the document inspector");
        check(take(find("remakeVideoReviewTarget").snapshot()).text=="First","Review lost the submitted artboard");
        check(!take(find("remakeVideoReviewApply").snapshot()).enabled,"An unfinished generation was applicable");
        run();
        check(take(find("remakeVideoReviewApply").snapshot()).enabled,"The completed video was not applicable");
        check(take(find("remakeVideoReviewCount").snapshot()).text=="2 videos",
              "Review did not show the actual number of results");
        (void)find("remakeVideoReviewResult");
        good(find("reviewMediaPlay").activate());
        check(tasks.size()==1,"The remake review did not dispatch video preview decoding");
        run();(void)find("reviewMediaFrame");
        const auto before=shell->documentSession()->snapshot();
        good(find("remakeVideoReviewApply").activate());
        check(before->layers.empty() && tasks.size()==1,"Review did not dispatch video decoding");
        run();
        const auto after=shell->documentSession()->snapshot();
        if (after->layers.size()!=1 || shell->documentSession()->selectedArtboard.get()!="b")
            std::cerr<<"Video review apply status: "<<shell->canvasFiles()->status.get()<<"; error: "<<shell->canvasFiles()->error.get()
                     <<"; layers: "<<after->layers.size()<<"; selected: "<<shell->documentSession()->selectedArtboard.get()<<'\n';
        check(after->layers.size()==1 && shell->documentSession()->selectedArtboard.get()=="b",
              "Video review changed the wrong board or selection");
        const auto *layer=std::get_if<VideoLayer>(&after->layers.front());
        check(layer && layer->properties.artboardId==std::optional<std::string>{"a"} && layer->properties.frameRange &&
              layer->properties.frameRange->firstFrame==2,"Video review did not apply to the captured board and playhead");
        // Exercise result selection, non-destructive discard and stale document
        // handling with the same queue data and injected services.
        const auto job=shell->generationQueue()->jobs.get().front();
        std::string selected;int discarded=0;
        auto review=RemakeVideoReviewModel::create(shell->documentSession(),shell->generationQueue(),job,shell->canvasFiles(),
            [&](const vm::Value &entry)->ii::core::Result<void>{selected=vm::text(vm::get(entry,"path"));return {};},
            [&]{++discarded;},true);
        (void)shell->documentSession()->title.set("renamed.iisc");
        check(review->title.get()=="renamed.iisc","Review did not update the document title");
        auto disabled=RemakeVideoReviewModel::create(shell->documentSession(),shell->generationQueue(),job,shell->canvasFiles(),
            [](const vm::Value &)->ii::core::Result<void>{return {};},[]{},false);
        check(!disabled->canApply.get(),"A disabled video importer was presented as available");
        check(review->multiple.get() && review->canApply.get(),"Multiple video results were not selectable");
        check(!review->selectResult(2),"An out-of-range result was accepted");
        good(review->selectResult(1));good(review->apply());
        check(selected==secondPath.string(),"The selected result was not passed to the application service");
        const auto outputs=shell->generationQueue()->outputs.get();
        review->discard();
        check(discarded==1 && shell->documentSession()->snapshot()==after && shell->generationQueue()->outputs.get()==outputs,
              "Discard modified the document or generation history");
        auto stale=RemakeVideoReviewModel::create(shell->documentSession(),shell->generationQueue(),job,shell->canvasFiles(),
            [](const vm::Value &)->ii::core::Result<void>{return {};},[]{},true);
        check(stale->canApply.get(),"The current target was unexpectedly unavailable");
        good(shell->documentSession()->attach(document,"replacement.iisc"));
        check(!stale->canApply.get() && !stale->apply(),"Replacing the document left the old video applicable");
        state->close();shell->disconnectGenerationQueue();shell->disconnectCanvasFiles();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
