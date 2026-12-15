#include "Dreamscapes/Native/NativeApplicationShell.h"
#include "Dreamscapes/Native/NativeArtboardExport.h"
#include "Dreamscapes/Views/Result/NativeReviewGallery.h"
#include "NativeAssets.h"
#include <Document/CanvasSampling.h>
#include <Render/FrameRenderer.h>
#include <Serialization/IiscCodec.h>
#include <iiFileProvider>
#include <iiVisualCodec/VideoCodec.h>
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
#include "iiGUI/WidgetState.h"
#endif
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}
int main(){
    using namespace dreamscapes;using namespace dreamscapes::native;using namespace iiSharedCanvas;
    try {
        iiFileProvider::native::TemporaryDirectory temporary(std::filesystem::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(temporary.isValid(),"Cannot create isolated video fixture");
        Document original;original.extent={64,64};original.timeline={{12,1},2};
        original.artboards={Artboard{"video","Movie",{{0,0},{64,64}},0xff000000,true}};
        original.assets.emplace_back(RasterAsset{"red",makeRasterLayer(64,64,0xffff0000)});
        original.assets.emplace_back(RasterAsset{"blue",makeRasterLayer(64,64,0xff0000ff)});
        LayerProperties animation{"animation","Animation"};animation.artboardId="video";
        original.layers.emplace_back(DynamicBitmapLayer{animation,KeyframedSource{{0,1}}});
        original.frames={{0,{{"animation","red"}}},{1,{{"animation","blue"}}}};
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;
        const auto output=take(renderArtboardExports(original,0,{"video"},options));
        const auto path=temporary.path()/"generated.mp4";
        const auto &bytes=output.front().bytes;
        iiFileProvider::native::File::write(path,std::string(reinterpret_cast<const char *>(bytes.data()),bytes.size()));
        const auto decoded=take(importCanvasVideo(path,{},temporary.path()));
        const auto *video=decoded.document.assets.size()==1?std::get_if<VideoAsset>(&decoded.document.assets.front()):nullptr;
        const auto red=resolveDocumentVideo(decoded.document,0,decoded.media);
        const auto blue=resolveDocumentVideo(decoded.document,1,decoded.media);
        check(video && video->encoded && video->encoded->frameCount==2 && video->frames.empty() &&
              video->frameRate.numerator==12 && video->frameRate.denominator==1 &&
              red.frames.size()==1 && blue.frames.size()==1 &&
              ((red.frames[0].pixels.pixels[0]>>16)&0xff)>150 && (blue.frames[0].pixels.pixels[0]&0xff)>150,
              "The generated video did not preserve its frames and rational rate");
        const auto subtitles=importCanvasVideo(std::filesystem::path(DREAMSCAPES_TEST_RESOURCES)/"test/video/display-subtitle-only.mkv",{},temporary.path());
        check(!subtitles && subtitles.error().code==ii::core::ErrorCode::unsupported,
              "Video application silently discarded a subtitle stream");

        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> jobs;
        auto shell=NativeApplicationShell::create(queueReadySvg);
        good(shell->connectCanvasFiles(loop,[&](ii::runtime::Task task){jobs.push_back(std::move(task));return true;}));
        good(shell->setGenerationModelCatalog({{"video-a","Video A",false,true}}));
        good(shell->connectGenerationQueue(loop,[&](ii::runtime::Task task){jobs.push_back(std::move(task));return true;},
            [&](const auto &,const auto &,const auto &,const auto &emit) {
                emit(vm::Value(vm::Object{{"path",vm::Value(path.string())},{"mediaType",vm::Value("Video")},
                                          {"mediaSource",vm::Value(path.string())}}));
                return generation::QueueCompletion{generation::QueueState::Completed,{}};
            },false,true));
        auto run=[&] {check(jobs.size()==1,"Expected one queued worker task");auto task=std::move(jobs.front());jobs.clear();task();(void)loop.poll();};
        Document document;document.extent={160,64};document.timeline={{24,1},4};
        document.artboards={Artboard{"a","A",{{0,0},{64,64}}},Artboard{"b","B",{{80,0},{64,64}}}};
        good(shell->documentSession()->attach(document,"Targets.iisc"));good(shell->documentSession()->seek(3));
        const auto generation=take(shell->submitArtboardGeneration(true,vm::Value(vm::Object{
            {"model",vm::Value("video-a")},{"prompt",vm::Value("A moving scene")}})));
        run();good(shell->documentSession()->selectArtboard("b"));
        auto entries=shell->generationQueue()->outputs.get();check(entries.size()==1,"Generated video was not reported");
        auto entry=vm::object(entries.front().entry);entry["jobId"]=vm::Value(generation->id);
        const auto sourceSnapshot=shell->documentSession()->snapshot();
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
        good(shell->navigate("review"));
        ii::runtime::FrameLoop frames(loop);
        ii::gui::detail::WidgetFrameHooks hooks;
        hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        hooks.frames=[&]() -> ii::core::Result<ii::runtime::FrameLoop *> {return &frames;};
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        auto host=take(state->content_host({},"review",{1200,800}));
        good(host.set_content([&](ii::gui::WidgetBuilder &builder){return shell->page.get()->build(builder);}));
        (void)take(state->drawing_snapshot({1200,800}));
        auto gallery=shell->reviewGallery();check(bool(gallery),"Review did not mount its gallery");
        shell->reviewSession()->selectAt(0);
        check(gallery->canEdit.get(),"The review disabled application of a captured video result");
        gallery->edit();
#else
        good(shell->applyGenerationResult(vm::Value(entry)));
#endif
        check(shell->canvasFiles()->busy.get() && jobs.size()==1,"Video application did not use the file worker");
        good(shell->documentSession()->editPublication("title","Edited while decoding"));run();
        const auto *result=shell->documentSession()->document();
        if (!result || result->layers.size()!=1 || result->timeline.frameCount!=7 ||
            shell->documentSession()->selectedArtboard.get()!="b")
            std::cerr<<"Video apply status: "<<shell->canvasFiles()->status.get()<<"; error: "<<shell->canvasFiles()->error.get()
                     <<"; layers: "<<(result?result->layers.size():0)<<"; frames: "<<(result?result->timeline.frameCount:0)
                     <<"; selected: "<<shell->documentSession()->selectedArtboard.get()<<'\n';
        check(result && result->layers.size()==1 && result->timeline.frameCount==7 &&
              shell->documentSession()->selectedArtboard.get()=="b" && shell->documentSession()->layers.get().empty() &&
              result->publicationMetadata && result->publicationMetadata->title=="Edited while decoding" &&
              sourceSnapshot->layers.empty(),"Applying video lost its captured target or intervening edits");
        const auto *layer=std::get_if<VideoLayer>(&result->layers.front());
        const auto targetRed=resolveDocumentVideo(*result,3,shell->documentSession()->media());
        const auto targetBlue=resolveDocumentVideo(*result,5,shell->documentSession()->media());
        const auto saved=createCanvasFile(temporary.path()/"generated-canvas.iisc",*result,shell->documentSession()->media());
        check(layer && layer->properties.artboardId==std::optional<std::string>{"a"} && layer->properties.frameRange &&
              layer->properties.frameRange->firstFrame==3 && layer->properties.frameRange->lastFrame==6 &&
              targetRed.frames.size()==1 && targetBlue.frames.size()==1 &&
              targetRed.frames[0].pixels.pixels[0]!=targetBlue.frames[0].pixels.pixels[0] &&
              saved && openCanvasFile(temporary.path()/"generated-canvas.iisc"),"Video layer timing, frame order or serialization is incorrect");
        auto wrong=entry;wrong["path"]=vm::Value((temporary.path()/"unrelated.mp4").string());
        check(!shell->applyGenerationResult(vm::Value(wrong)),"An unrelated video was accepted as the generation output");
        const auto oldGeneration=shell->documentSession()->documentGeneration.get();
        good(shell->canvasFiles()->applyArtboardVideo(path,oldGeneration,"a",3));
        good(shell->documentSession()->attach(document,"Replacement.iisc"));run();
        check(shell->documentSession()->snapshot()->layers.empty() && !shell->canvasFiles()->error.get().empty(),
              "A delayed video application changed a replacement document");
#if DREAMSCAPES_HAVE_IIGUI_WIDGET_STATE
        state->close();
#endif
        shell->disconnectGenerationQueue();shell->disconnectCanvasFiles();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
