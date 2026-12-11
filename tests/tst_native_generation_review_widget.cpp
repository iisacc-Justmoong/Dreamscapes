#include "Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.h"
#include "Dreamscapes/Views/Result/NativeReviewMediaView.h"
#include "Dreamscapes/Views/Home/NativeHomeComposerFactory.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include "NativeFailureTestHelpers.h"
#include <iiGUI/WidgetState.h>
#include <iiFileProvider>
#include <iiSDKCore>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

template<class T> T take(ii::core::Result<T> value) {if (!value) throw std::runtime_error(value.error().message);return std::move(*value);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
std::string detail(const std::shared_ptr<dreamscapes::review::GenerationReviewWorkspace> &model,const std::string &key) {
    for (const auto &row:model->details.get()) if (row->key==key) return row->value;
    return {};
}
void projection() {
    using namespace dreamscapes;
    auto session=std::make_shared<review::Session>();auto queue=review::QueueModel::create(session);
    auto failure=std::make_shared<failure::FailureDetailsModel>();
    std::vector<std::function<void(vm::Value)>> completions;std::vector<std::string> requestedPaths;
    auto model=review::GenerationReviewWorkspace::create(session,queue,{},failure,{},{},{},{},{},
        [&](std::string path,std::function<void(vm::Value)> done){requestedPaths.push_back(std::move(path));completions.push_back(std::move(done));});
    const auto result=[](const char *name,const char *image,const char *doc) {
        return vm::Value(vm::Object{{"id",vm::Value("job")},{"displayName",vm::Value(name)},
            {"imageSource",vm::Value(image)},{"thumbnailSource",vm::Value(image)},
            {"linkedDocumentPath",vm::Value(doc)},{"width",vm::Value(1536)},{"height",vm::Value(1024)},
            {"prompt",vm::Value("A real prompt")},{"advancedParameters",vm::Value(vm::Object{
                {"seed",vm::Value(-1)},{"steps",vm::Value(25)},{"cfgScale",vm::Value(7.0)}})}});
    };
    const auto first=result("one.png","file:///one.png","/tmp/one.iisc");
    auto secondFields=vm::object(result("two.png","file:///two.png",""));
    secondFields.erase("linkedDocumentPath");secondFields["documentSource"]=vm::Value("file:///tmp/two%20words.iisc");
    const auto second=vm::Value(std::move(secondFields));
    session->replaceEntries({first,second});
    check(completions.size()==1,"linked document was not requested");
    session->selectAt(1);
    check(completions.size()==2 && requestedPaths.back()=="/tmp/two words.iisc" && model->title.get()=="two.png",
          "result selection or percent-encoded local document URL did not update the preview");
    completions[0](vm::Value(vm::Object{{"modelName",vm::Value("stale model")}}));
    check(detail(model,"model")!="stale model","a stale document response replaced the current inspector");
    completions[1](vm::Value(vm::Object{{"modelName",vm::Value("document model")},{"format",vm::Value("IISC 1.50")},
        {"pixelAspect",vm::Value("1:1")},{"artboards",vm::Value("2")}}));
    check(detail(model,"model")=="document model" && detail(model,"format")=="IISC 1.50" &&
          detail(model,"artboards")=="2" && detail(model,"ratio")=="3:2" && detail(model,"steps")=="25" &&
          detail(model,"seed")=="Not recorded","recorded metadata or missing seed was incorrectly projected");
    review::QueueSnapshot live{.jobs=vm::Value(vm::Array{vm::Value(vm::Object{{"id",vm::Value("active")},
        {"state",vm::Value("running")},{"mediaType",vm::Value("Image")}})}),
        .inference=vm::Value(vm::Object{{"state",vm::Value("denoising")},{"step",vm::Value(2)},{"total",vm::Value(7)}}),
        .previewJobId="active",.previewSource="file:///actual-preview.png"};
    queue->setCancelHandler([](const auto &){});good(queue->setSnapshot(live));
    check(model->thumbnails.get().size()==3 && model->title.get()=="two.png" && model->canCancel.get(),
          "a running preview displaced the explicit selection or queue state");
    model->thumbnails.get().front()->select();
    check(model->title.get()=="Generating preview" && model->details.get().empty(),"live preview selection showed stale asset details");
    model->thumbnails.get().back()->select();
    check(model->title.get()=="one.png" && session->selectedCount()==1,"thumbnail selection did not select the corresponding result");
    session->replaceEntries({first,second,result("three.png","file:///three.png","")});
    check(model->title.get()=="one.png" && session->selectedCount()==1,"a new output changed the explicit selection");
    live.previewSource.clear();good(queue->setSnapshot(live));
    check(model->thumbnails.get().size()==3,"a missing live preview fabricated a thumbnail");
    const auto video=vm::Value(vm::Object{{"id",vm::Value("video-job")},{"mediaType",vm::Value("Video")},
        {"displayName",vm::Value("video.mp4")},{"path",vm::Value("/tmp/video.mp4")},
        {"fps",vm::Value(24)},{"duration",vm::Value(3)}});
    session->replaceEntries({first,second,result("three.png","file:///three.png",""),video});
    check(model->thumbnails.get().size()==4 && !model->thumbnails.get().front()->hasImage.get(),
          "a video without a poster disappeared from the results list");
    model->thumbnails.get().front()->select();
    check(model->title.get()=="video.mp4" && model->showMedia.get() && detail(model,"fps")=="24" &&
          detail(model,"videoDuration")=="3","video selection or recorded video information was lost");
    model->sizeChanged(700,800,256,320,400,12,12);
    NativeReviewMediaBackend videoView(model->media,{});
    check(videoView.previewMessage()=="Preview unavailable","a disabled video player suggested an unavailable play action");
    check(model->compact.get() && model->showCenter.get() && !model->showInspector.get(),"compact preview did not fit the window");
    model->setCompactPanel(2);
    check(model->showInspector.get() && !model->showCenter.get(),"compact details could not be opened");
    model->setCompactPanel(1);
    check(model->showQueue.get() && !model->showInspector.get(),"compact results could not be opened");
    model->thumbnails.get().front()->select();
    check(model->showCenter.get(),"choosing a compact result did not return to its preview");
    model->toggleGallery();check(model->reviewingAll.get(),"the existing result review was not reachable");
    model->toggleGallery();check(!model->reviewingAll.get() && model->title.get()=="video.mp4",
          "returning from result review lost the focused generation");
}
void linkedDocument() {
    using namespace dreamscapes;
    namespace fs=std::filesystem;
    iiFileProvider::native::TemporaryDirectory temporary(fs::canonical(fs::path(__FILE__).parent_path().parent_path()/"resources"));
    check(temporary.isValid(),"cannot create linked document fixture");
    auto path=temporary.path()/"linked.iisc";
    iiSharedCanvas::Document document;document.extent={16,8};
    iiSharedCanvas::StableDiffusionMetadata recipe;recipe.positivePrompt="Stored prompt";recipe.batchSize=2;
    iiSharedCanvas::StableDiffusionSamplingPass pass;pass.seed=42;pass.steps=24;pass.cfgScale=6.5;pass.samplerName="Euler";
    recipe.samplingPasses.push_back(pass);document.stableDiffusionMetadata=recipe;
    const auto created=take(native::createCanvasFile(path,document));
    ii::runtime::EventLoop loop;std::vector<std::function<void()>> work;
    auto reader=review::makeProgressDocumentReader(loop.sender(),[&](auto task){work.push_back(std::move(task));return true;});
    vm::Value actual;bool done=false;
    reader(path.string(),[&](vm::Value value){actual=std::move(value);done=true;});
    check(!done && work.size()==1,"document read did not use the injected worker");
    auto task=std::move(work.front());work.clear();task();check(!done,"document result bypassed the owner event loop");
    (void)loop.poll();
    check(done && vm::text(vm::get(actual,"format")).starts_with("IISC 1.") &&
          vm::text(vm::get(actual,"prompt"))=="Stored prompt" && vm::number(vm::get(actual,"seed"))==42 &&
          vm::number(vm::get(actual,"steps"))==24 && vm::text(vm::get(actual,"sampler"))=="Euler" &&
          vm::text(vm::get(actual,"generationData"))=="Recorded","real linked document metadata was not projected");
    const auto after=take(native::openCanvasFile(path));
    check(after.version.revision==created.version.revision,"reading linked document metadata changed the file");
}
int main() {
    try {
        projection();
        linkedDocument();
        using namespace dreamscapes;
        ii::runtime::EventLoop loop;
        auto session=std::make_shared<review::Session>();auto queue=review::QueueModel::create(session);
        auto failure=std::make_shared<failure::FailureDetailsModel>();failure->motionEnabled.set(false);
        auto composer=home::HomeComposerModel::create();home::HomeComposerSnapshot draft;
        draft.mediaType="Image";draft.aspectRatio="1:1";draft.outputCount=1;draft.seed=-1;draft.seedLabel="Random";
        draft.choices.media={{"Image","Image"},{"Video","Video"}};draft.choices.ratios={{"1:1","1:1"}};
        draft.choices.counts={{"1","1 image"}};draft.choices.resolutions={{"512","512 × 512"}};
        draft.shortSide=512;draft.resolutionLabel="512 × 512";draft.generationAvailable=true;
        good(composer->setSnapshot(draft));int submissions=0;
        good(composer->setHandler([&](const home::HomeComposerCommand &command) -> ii::core::Result<void> {
            if (command.kind==home::HomeComposerCommandKind::submit) ++submissions;return {};
        }));
        home::HomeComposerLabels labels{"Prompt","Prompt","Clear","Negative prompt","Done","Media","Model","Choose model",
            "Aspect ratio","Resolution","Batch size","Duration","Frame rate","Preset","Load preset","Save preset","Name",
            "Save","Cancel","Seed","Random","Apply","Attach images","Paint canvas","Advanced parameters","More controls","Generate",
            [](int count,bool video){return std::to_string(count)+(video?" videos":" images");},[](const auto &name){return "Remove "+name;}};
        auto panel=home::createHomeComposerPanel(composer,std::move(labels),
            {1000,600,400,{65,1,22,93,138,71},{327,88,144,96,120,228,152},true},{8,12,22,37,44});
        auto model=review::GenerationReviewWorkspace::create(session,queue,{},failure,{},{},{},
            home::homeComposerPanelSource(panel),panel);
        ii::gui::detail::WidgetFrameHooks hooks;
        hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        auto tree=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        auto root=take(tree->content_host({},"reviewRoot",{1200,800}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder) {return review::buildGenerationReviewWorkspace(builder,{},model);}));
        try {(void)take(tree->drawing_snapshot({1200,800}));} catch (...) {
            for (const auto &node:take(tree->snapshots()))
                if (node.id.find("generationReview")!=std::string::npos || node.id.find("generationPreview")!=std::string::npos ||
                    node.id.find("homeComposerPanel")!=std::string::npos)
                    std::cerr<<node.id<<" "<<node.bounds.width<<"x"<<node.bounds.height<<'\n';
            std::cerr<<"model "<<model->width.get()<<"x"<<model->height.get()<<" composer "<<model->composerHeight.get()<<'\n';
            throw;
        }
        bool foundQueue=false,foundInspector=false,foundComposer=false;ii::gui::Widget host,generate,stage;
        for (const auto &node:take(tree->snapshots())) {
            foundQueue|=node.id.ends_with("/reviewQueue");foundInspector|=node.id.ends_with("/reviewInspector");
            foundComposer|=node.id.ends_with("/homeComposerPanel");
            if (node.id.ends_with("/homeActionPrimary")) generate=take(tree->find(node.id));
            if (node.id.ends_with("/generationPreviewStage")) stage=take(tree->find(node.id));
            if (node.id.ends_with("/generationFailureView/@native-content")) host=take(tree->find(node.id));
        }
        if (!foundQueue || !foundInspector) throw std::runtime_error("generation review did not mount queue and inspector: width="+
            std::to_string(model->width.get())+" queue="+std::to_string(model->showQueue.get())+
            " inspector="+std::to_string(model->showInspector.get()));
        check(foundComposer && !generate.is_null(),"the real Quick Generate controls were not mounted");
        if (stage.is_null() || take(stage.snapshot()).bounds.height<200) {
            for (const auto &node:take(tree->snapshots()))
                if (node.id.find("generationReview")!=std::string::npos || node.id.find("generationPreview")!=std::string::npos ||
                    node.id.find("homeComposerPanel")!=std::string::npos)
                    std::cerr<<node.id<<" "<<node.bounds.width<<"x"<<node.bounds.height<<'\n';
            throw std::runtime_error("preview stage did not fill the available height: "+std::to_string(stage.is_null()?0:take(stage.snapshot()).bounds.height)+
                                     " composer="+std::to_string(model->composerHeight.get()));
        }
        good(generate.activate());check(submissions==1,"the mounted Quick Generate action did not reach the draft");
        session->replaceEntries({vm::Value(vm::Object{{"id",vm::Value("job")},{"imageSource",vm::Value("file:///first.png")},
            {"thumbnailSource",vm::Value("file:///first.png")},{"displayName",vm::Value("first.png")}}),
            vm::Value(vm::Object{{"id",vm::Value("job")},{"imageSource",vm::Value("file:///second.png")},
            {"thumbnailSource",vm::Value("file:///second.png")},{"displayName",vm::Value("second.png")}})});
        (void)take(tree->drawing_snapshot({1200,800}));
        ii::gui::Widget list,viewport;
        for (const auto &node:take(tree->snapshots())) {
            if (node.id.ends_with("/generationThumbnails")) list=take(tree->find(node.id));
            if (node.id.ends_with("/generationThumbnails/viewport")) viewport=take(tree->find(node.id));
        }
        check(!list.is_null() && model->thumbnails.get().size()==2,"result thumbnails did not mount");
        check(!viewport.is_null() && take(viewport.snapshot()).bounds.height>300,"thumbnail list did not fill the available height");
        auto tile=take(list.keyed_content_item(model->thumbnails.get().front()->token,"generationThumbnailSelect"));
        const auto bounds=take(tile.snapshot()).bounds;
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=bounds.x+2,.y=bounds.y+2,.buttons=1}));
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=bounds.x+2,.y=bounds.y+2}));
        check(model->title.get()=="second.png" && session->selectedCount()==1,"clicking a displayed thumbnail did not select its result");
        auto entries=session->entries();
        entries.emplace_back(vm::Object{{"id",vm::Value("video-job")},{"mediaType",vm::Value("Video")},
            {"displayName",vm::Value("video.mp4")},{"path",vm::Value("/tmp/video.mp4")}});
        session->replaceEntries(entries);(void)take(tree->drawing_snapshot({1200,800}));
        tile=take(list.keyed_content_item(model->thumbnails.get().front()->token,"generationThumbnailSelect"));
        const auto videoBounds=take(tile.snapshot()).bounds;
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=videoBounds.x+videoBounds.width/2,
                          .y=videoBounds.y+videoBounds.height/2,.buttons=1}));
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=videoBounds.x+videoBounds.width/2,
                          .y=videoBounds.y+videoBounds.height/2}));
        if (model->title.get()!="video.mp4") {
            const auto visible=take(viewport.snapshot()).bounds;
            throw std::runtime_error("a video placeholder could not be selected: title="+model->title.get()+
                " tile="+std::to_string(videoBounds.x)+","+std::to_string(videoBounds.y)+","+
                std::to_string(videoBounds.width)+","+std::to_string(videoBounds.height)+" viewport="+
                std::to_string(visible.x)+","+std::to_string(visible.y)+","+std::to_string(visible.width)+","+std::to_string(visible.height));
        }
        ii::gui::Widget allResults;
        for (const auto &node:take(tree->snapshots())) if (node.id.ends_with("/generationReviewAll")) allResults=take(tree->find(node.id));
        good(allResults.activate());(void)take(tree->drawing_snapshot({1200,800}));
        bool foundGallery=false;
        for (const auto &node:take(tree->snapshots())) foundGallery|=node.id.ends_with("/reviewBody");
        check(foundGallery,"the previous result-review controls were not mounted");
        for (const auto &node:take(tree->snapshots())) if (node.id.ends_with("/generationReviewAll")) allResults=take(tree->find(node.id));
        good(allResults.activate());(void)take(tree->drawing_snapshot({1200,800}));
        auto modal=take(host.content_item("failureDetails"));
        good(failure->setReport(vm::Value(vm::Object{{"details",vm::Value("Actual failure evidence")}})));
        failure->show();(void)take(tree->drawing_snapshot({1200,800}));
        auto branch=take(failureReportBranch(modal,"failureExplanationText"));
        auto field=take(branch.content_item("failureExplanationText"));
        auto snapshot=take(field.snapshot());
        if (!snapshot.read_only || take(field.text_content({0,snapshot.text_length})).text!="Actual failure evidence")
            throw std::runtime_error("generation failure popup did not expose selectable text");
        good(take(modal.popup_content("failureDetails.action-0")).activate());
        tree->close();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
