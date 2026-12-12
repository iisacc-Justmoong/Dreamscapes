#include "Dreamscapes/Native/NativeApplicationShell.h"
#include "Dreamscapes/Native/NativeApplicationShellView.h"
#include "Dreamscapes/Native/NativeArtboardExport.h"
#include "Dreamscapes/Views/Result/NativeReviewGallery.h"
#include "NativeAssets.h"
#include "iiGUI/WidgetState.h"
#include <Document/CanvasSampling.h>
#include <Render/FrameRenderer.h>
#include <Serialization/IiscCodec.h>
#include <iiFileProvider>
#include <iiVisualCodec/ImageCodec.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}

// The runner and file service share a controlled executor. The fixture tests
// the real UI review action and editor document without opening an OS window.
int main(){
    using namespace dreamscapes;using namespace dreamscapes::native;using namespace iiSharedCanvas;
    try {
        namespace fs=std::filesystem;
        iiFileProvider::native::TemporaryDirectory temporary(fs::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(temporary.isValid(),"Cannot create isolated generation fixtures");
        const auto imagePath=temporary.path()/"generated.png",videoPath=temporary.path()/"generated.mp4";
        std::vector<std::uint8_t> rgba(64*64*4,0xff);rgba[3]=0;
        auto image=ii::visual::image::encode_png({64,64,ii::visual::image::PixelFormat::rgba8,0,rgba});
        check(bool(image),"Cannot encode the image fixture");
        iiFileProvider::native::File::write(imagePath,std::string(reinterpret_cast<const char *>(image->data()),image->size()));
        Document source;source.extent={64,64};source.timeline={{12,1},2};
        source.artboards={Artboard{"board","Movie",{{0,0},{64,64}},0x00000000,true}};
        source.assets.emplace_back(RasterAsset{"red",makeRasterLayer(64,64,0xffff0000)});
        source.assets.emplace_back(RasterAsset{"blue",makeRasterLayer(64,64,0xff0000ff)});
        LayerProperties animation{"animation","Animation"};animation.artboardId="board";
        source.layers.emplace_back(DynamicBitmapLayer{animation,KeyframedSource{{0,1}}});
        source.frames={{0,{{"animation","red"}}},{1,{{"animation","blue"}}}};
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;
        const auto output=take(renderArtboardExports(source,0,{"board"},options));
        const auto &encoded=output.front().bytes;
        iiFileProvider::native::File::write(videoPath,std::string(reinterpret_cast<const char *>(encoded.data()),encoded.size()));

        // Home and the initial remake screen must create the same artboard
        // contract instead of a document with no selectable target.
        auto createShell=NativeApplicationShell::create(queueReadySvg);
        good(createShell->navigate("canvas"));
        auto workspace=createShell->canvasWorkspace();
        good(workspace->customSize());good(workspace->edit("draftWidth","64"));good(workspace->edit("draftHeight","64"));
        good(workspace->createCanvas());
        const auto created=createShell->documentSession()->snapshot();
        check(created && created->artboards.size()==1 && !createShell->documentSession()->selectedArtboard.get().empty() &&
              created->artboards.front().region.extent.width==64,"Home canvas creation did not open a selectable artboard");
        {
            ii::runtime::EventLoop compactLoop;ii::runtime::FrameLoop compactFrames(compactLoop);
            ii::gui::detail::WidgetFrameHooks hooks;
            hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *>{return &compactLoop;};
            hooks.frames=[&]() -> ii::core::Result<ii::runtime::FrameLoop *>{return &compactFrames;};
            auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
            auto host=take(state->content_host({},"compact",{320,800}));
            good(host.set_content([&](ii::gui::WidgetBuilder &builder){return buildNativeRemakeApplicationShell(builder,{},createShell);}));
            auto find=[&](std::string_view id){(void)take(state->drawing_snapshot({320,800}));
                for(const auto &node:take(state->snapshots()))
                    if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
                throw std::runtime_error("Missing compact editor control "+std::string(id));};
            for(const auto id:{"remakeDocumentImage","remakeDocumentVideo","remakeDocumentSave"}) {
                const auto bounds=take(find(id).snapshot()).bounds;
                check(bounds.width>0 && bounds.x>=0 && bounds.x+bounds.width<=320,"A compact editor action is outside the viewport");
            }
            good(find("remakeDocumentVideo").activate());
            check(take(find("remakeGenerationTitle").snapshot()).text=="Local video generation",
                  "Compact editor cannot open video generation");
            state->close();
        }

        auto runCase=[&](bool video,bool existingDocument){
            ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> jobs;
            auto shell=NativeApplicationShell::create(queueReadySvg);
            auto submit=[&](ii::runtime::Task task){jobs.push_back(std::move(task));return true;};
            good(shell->connectCanvasFiles(loop,submit));
            good(shell->setGenerationModelCatalog({{"image-a","Image A",true,false},{"video-a","Video A",false,true}}));
            good(shell->connectGenerationQueue(loop,submit,[&](const auto &request,const auto &,const auto &,const auto &emit){
                const auto path=request.media=="Video"?videoPath:imagePath;
                emit(vm::Value(vm::Object{{"path",vm::Value(path.string())},{"mediaType",vm::Value(request.media)},
                    {"isImage",vm::Value(request.media=="Image")},{"mediaSource",vm::Value(path.string())}}));
                return generation::QueueCompletion{generation::QueueState::Completed,{}};
            },true,true));
            if(existingDocument){
                Document document;document.extent={64,64};document.artboards={Artboard{"selected","Selected",{{0,0},{64,64}},0,true}};
                good(shell->documentSession()->attach(document,"Existing.iisc",true));
            }
            good(shell->navigate(video?"video":"image"));
            auto draft=shell->generation(video);good(draft->selectModelAt(0));good(draft->edit("prompt","A changing scene"));
            good(draft->submit());
            const auto job=shell->generationQueue()->jobs.get().back();
            check(existingDocument==bool(job->request.artboardTarget),"Generation did not capture the active document target");
            if(existingDocument)check(job->request.artboardTarget->artboardId=="selected","Generation captured the wrong artboard");
            auto run=[&]{check(jobs.size()==1,"Expected one queued operation");auto task=std::move(jobs.front());jobs.clear();task();(void)loop.poll();};
            run();
            ii::runtime::FrameLoop frames(loop);
            ii::gui::detail::WidgetFrameHooks hooks;
            hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
            hooks.frames=[&]() -> ii::core::Result<ii::runtime::FrameLoop *> {return &frames;};
            auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
            const double viewportWidth=video && !existingDocument?480:1200;
            auto host=take(state->content_host({},"review",{viewportWidth,800}));
            good(host.set_content([&](ii::gui::WidgetBuilder &builder){return shell->page.get()->build(builder);}));
            (void)take(state->drawing_snapshot({viewportWidth,800}));
            auto gallery=shell->reviewGallery();check(bool(gallery),"Generation review did not mount");
            shell->reviewSession()->selectAt(0);
            if(video){
                auto find=[&](std::string_view id){(void)take(state->drawing_snapshot({viewportWidth,800}));
                    for(const auto &node:take(state->snapshots()))
                        if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
                    throw std::runtime_error("Missing video preview control "+std::string(id));};
                good(find("reviewMediaPlay").activate());
                check(jobs.size()==1,"Video preview did not use the file worker");run();
                (void)find("reviewMediaFrame");
            }
            check(gallery->canEdit.get(),"Generated media could not open in the editor");
            gallery->edit();check(jobs.size()==1,"Editor import did not run on the file worker");
            check(!gallery->canEdit.get(),"Review allowed another edit while the first import was running");
            gallery->edit();check(jobs.size()==1 && shell->canvasFiles()->error.get().empty(),"A repeated edit disrupted the in-flight import");
            run();
            const auto document=shell->documentSession()->snapshot();
            check(document && document->artboards.size()==1 && document->layers.size()==1 &&
                  !shell->documentSession()->selectedArtboard.get().empty() && shell->documentSession()->dirty.get() &&
                  layerProperties(document->layers.front()).artboardId==std::optional<std::string>{document->artboards.front().id},
                  "Generated media did not become an editable artboard layer");
            if(video){
                const auto *layer=std::get_if<VideoLayer>(&document->layers.front());
                check(layer && document->timeline.frameCount>=2 && resolveVideoFrameAt(*document,*layer,0) &&
                      resolveVideoFrameAt(*document,*layer,1),"Generated video did not reach the editor timeline");
                const auto first=renderArtboard(*document,0,document->artboards.front().id);
                const auto last=renderArtboard(*document,document->timeline.frameCount-1,document->artboards.front().id);
                check(first.ok() && last.ok() && !first.pixels.pixels.empty() && !last.pixels.pixels.empty() &&
                      first.pixels.pixels.front()!=last.pixels.pixels.front(),
                      "Generated video frames did not reach the editor renderer");
            }else check(std::get_if<StaticBitmapLayer>(&document->layers.front()),"Generated image did not become a bitmap layer");
            check(encodeIisc(*document).ok(),"Generated editor document cannot be saved");
            good(shell->documentSession()->selectLayer(layerProperties(document->layers.front()).id));
            good(shell->documentSession()->setLayerOpacity(layerProperties(document->layers.front()).id,0.5));
            check(layerProperties(shell->documentSession()->snapshot()->layers.front()).opacity==0.5,
                  "The generated layer did not accept editor changes");
            good(shell->documentSession()->undo());
            check(layerProperties(shell->documentSession()->snapshot()->layers.front()).opacity==1.0,
                  "Undo did not restore the generated layer opacity");
            if (existingDocument) {
                good(shell->documentSession()->undo());
                check(shell->documentSession()->snapshot()->layers.empty(),
                      "Undo did not remove the applied generation result");
                good(shell->documentSession()->redo());
                check(shell->documentSession()->snapshot()->layers.size()==1,
                      "Redo did not restore the applied generation result");
            }
            good(shell->documentSession()->redo());
            check(layerProperties(shell->documentSession()->snapshot()->layers.front()).opacity==0.5,
                  "Redo did not restore the generated layer opacity");
            state->close();shell->disconnectGenerationQueue();shell->disconnectCanvasFiles();
        };
        runCase(false,false);runCase(true,false);runCase(false,true);runCase(true,true);
        // An output that cannot fit the editor must be rejected before the
        // generation worker starts, for both a new document and an artboard.
        for (const bool existingDocument:{false,true}) {
            ii::runtime::EventLoop capacityLoop;std::vector<ii::runtime::Task> pending;
            auto capacity=NativeApplicationShell::create(queueReadySvg);
            good(capacity->setGenerationModelCatalog({{"video-a","Video A",false,true}}));
            good(capacity->connectGenerationQueue(capacityLoop,[&](auto task){pending.push_back(std::move(task));return true;},
                [](const auto &,const auto &,const auto &,const auto &){return generation::QueueCompletion{generation::QueueState::Completed,{}};},false,true));
            if(existingDocument){
                Document document;document.extent={1920,1088};
                document.artboards={Artboard{"large","Large",{{0,0},{1920,1088}},0,true}};
                good(capacity->documentSession()->attach(document,"Large.iisc",true));
            }
            good(capacity->navigate("video"));auto draft=capacity->generation(true);
            good(draft->selectModelAt(0));good(draft->edit("prompt","A large scene"));
            if(!existingDocument){good(draft->edit("width","1920"));good(draft->edit("height","1088"));}
            const auto rejected=draft->submit();
            check(!rejected && pending.empty() && capacity->generationQueue()->jobs.get().empty(),
                  "An uneditable video started generation");
            check(rejected.error().message.find("editor")!=std::string::npos,
                  "Video capacity rejection did not explain the editor limit");
            capacity->disconnectGenerationQueue();
        }
        // A legacy document without a board cannot be silently replaced by a
        // generated result; reject before starting an expensive generation.
        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto legacy=NativeApplicationShell::create(queueReadySvg);
        good(legacy->setGenerationModelCatalog({{"image-a","Image A",true,false}}));
        good(legacy->connectGenerationQueue(loop,[&](auto task){tasks.push_back(std::move(task));return true;},
            [](const auto &,const auto &,const auto &,const auto &){return generation::QueueCompletion{generation::QueueState::Completed,{}};},true,false));
        Document withoutBoard;withoutBoard.extent={64,64};good(legacy->documentSession()->attach(withoutBoard,"Legacy.iisc",true));
        good(legacy->navigate("image"));good(legacy->generation(false)->selectModelAt(0));
        good(legacy->generation(false)->edit("prompt","A scene"));
        check(!legacy->generation(false)->submit() && tasks.empty() && legacy->documentSession()->document()->artboards.empty(),
              "Generation started without an editable target in the open document");
        legacy->disconnectGenerationQueue();
        ii::runtime::EventLoop closedLoop;
        auto closed=NativeApplicationShell::create(queueReadySvg);
        good(closed->connectCanvasFiles(closedLoop,[](ii::runtime::Task){return true;}));
        closedLoop.request_stop();
        bool threw=false;ii::core::Result<void> openReview;
        try {openReview=closed->navigate("review");}catch(...){threw=true;}
        check(!threw && !openReview,"Unavailable preview services escaped the review navigation contract");
        closed->disconnectCanvasFiles();
        auto retired=NativeApplicationShell::create(queueReadySvg);
        {ii::runtime::EventLoop transient;good(retired->connectCanvasFiles(transient,[](ii::runtime::Task){return true;}));}
        threw=false;openReview={};
        try {openReview=retired->navigate("review");}catch(...){threw=true;}
        check(!threw && !openReview,"A retired event loop left a dangling preview factory");
        retired->disconnectCanvasFiles();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
