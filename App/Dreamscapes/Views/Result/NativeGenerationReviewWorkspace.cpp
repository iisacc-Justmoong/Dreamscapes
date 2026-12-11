#include "NativeGenerationReviewWorkspace.h"
#include "NativeReviewMediaView.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include "Dreamscapes/Views/Failure/NativeFailureDetailsView.h"
#include "NativeGenerationReviewWorkspace.generated.h"
#include <LVUI>
#include <iiNetwork>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace dreamscapes::review {
namespace {
std::string scalar(const vm::Value &value) {
    return std::visit([](const auto &v) -> std::string {
        using T=std::decay_t<decltype(v)>;
        if constexpr (std::same_as<T,std::string>) return v;
        else if constexpr (std::same_as<T,bool>) return v?"Yes":"No";
        else if constexpr (std::is_integral_v<T>) return std::to_string(v);
        else if constexpr (std::same_as<T,double>) {
            if (!std::isfinite(v)) return {};
            std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(12)<<v;return out.str();
        } else return {};
    },value.storage());
}
std::string field(const vm::Value &entry,std::string_view key) {
    auto result=scalar(vm::get(entry,key));
    if (result.empty()) result=scalar(vm::get(vm::get(entry,"advancedParameters"),key));
    if (result.empty()) result=scalar(vm::get(vm::get(entry,"videoParameters"),key));
    if (result.empty()) result=scalar(vm::get(vm::get(entry,"generationRecipe"),key));
    return result;
}
std::string first(const vm::Value &entry,std::initializer_list<std::string_view> names) {
    for (auto name:names) if (auto value=field(entry,name);!value.empty()) return value;
    return {};
}
std::string recorded(std::string value) {return value.empty()?"Not recorded":std::move(value);}
std::string linkedPath(const vm::Value &entry) {
    auto path=vm::text(vm::get(entry,"linkedDocumentPath"));
    if (path.empty()) path=vm::text(vm::get(entry,"documentSource"));
    if (path.starts_with("file://")) {
        auto part=std::string_view(path).substr(7);
        const auto suffix=part.find_first_of("?#");
        if (suffix!=part.npos) part=part.substr(0,suffix);
        if (part.starts_with("localhost/")) part.remove_prefix(9);
        if (part.empty() || part.front()!='/') return {};
        auto decoded=ii::network::wire::percent_decode(part);
        if (!decoded || decoded->find('\0')!=decoded->npos || !ii::core::valid_utf8(*decoded)) return {};
        path=std::move(*decoded);
#if defined(_WIN32)
        if (path.size()>2 && path[0]=='/' && path[2]==':') path.erase(0,1);
#endif
    }
    const auto native=ii::core::path_from_utf8(path);
    if (!native || !native->is_absolute() || native->lexically_normal()!=*native ||
        vm::lower(native->extension().string())!=".iisc") return {};
    return path;
}
std::string dimensions(const vm::Value &entry) {
    const auto width=vm::number(vm::get(entry,"width")),height=vm::number(vm::get(entry,"height"));
    if (width<=0 || height<=0 || !std::isfinite(width) || !std::isfinite(height) || width>1000000 || height>1000000) return {};
    return std::to_string(static_cast<long long>(width))+" × "+std::to_string(static_cast<long long>(height));
}
std::string ratio(const vm::Value &entry) {
    const auto w=vm::number(vm::get(entry,"width")),h=vm::number(vm::get(entry,"height"));
    if (w<=0 || h<=0 || !std::isfinite(w) || !std::isfinite(h) || w>1000000 || h>1000000) return {};
    const auto width=static_cast<int>(w),height=static_cast<int>(h),divisor=std::gcd(width,height);
    return divisor>0?std::to_string(width/divisor)+":"+std::to_string(height/divisor):std::string{};
}
// Newer iiSharedCanvas installations expose additional document color
// fields. Feature detection keeps this consumer ABI-compatible with the
// currently installed SDK instead of mixing headers from different versions.
template<class Document> void appendDocumentGraphics(const Document &doc,vm::Object &result) {
    if constexpr (requires {doc.pixelAspectRatio.numerator;doc.pixelAspectRatio.denominator;})
        result["pixelAspect"]=vm::Value(std::to_string(doc.pixelAspectRatio.numerator)+":"+std::to_string(doc.pixelAspectRatio.denominator));
    if constexpr (requires {doc.pixelsPerInch;})
        if (doc.pixelsPerInch) result["printResolution"]=vm::Value(*doc.pixelsPerInch);
    if constexpr (requires {doc.colorEncoding;}) if (doc.colorEncoding) {
        const auto &color=*doc.colorEncoding;
        const auto names=std::array{"Gray","RGB","CMYK","Lab","Multichannel"};
        const auto index=static_cast<std::size_t>(color.model);
        if (index<names.size()) result["colorModel"]=vm::Value(names[index]);
        result["bitDepth"]=vm::Value(std::to_string(static_cast<unsigned>(color.depth))+"-bit");
        result["workingProfile"]=vm::Value(color.working.id);result["previewProfile"]=vm::Value(color.preview.id);
    }
}
// Creates an owned projection while the verified file snapshot remains on the
// worker. Raster payloads are discarded before returning to the UI thread.
vm::Value documentProjection(const native::CanvasFileResult &source) {
    const auto &doc=source.document;
    vm::Object result{{"format",vm::Value("IISC "+std::to_string(doc.formatVersion.major)+"."+std::to_string(doc.formatVersion.minor))},
        {"canvas",vm::Value(doc.canvasMode==iiSharedCanvas::CanvasMode::Infinite?"Infinite":"Finite")},
        {"layersAssets",vm::Value(std::to_string(doc.layers.size())+" / "+std::to_string(doc.assets.size()))},
        {"artboards",vm::Value(std::to_string(doc.artboards.size()))},
        {"timeline",vm::Value(std::to_string(doc.timeline.frameCount)+" frames · "+
            std::to_string(doc.timeline.frameRate.numerator)+"/"+std::to_string(doc.timeline.frameRate.denominator)+" fps")},
        {"generationData",vm::Value(doc.stableDiffusionMetadata?"Recorded":"Not recorded")}};
    if (source.version.working) result["storageRevision"]=vm::Value(std::to_string(source.version.revision));
    appendDocumentGraphics(doc,result);
    if (doc.stableDiffusionMetadata) {
        const auto &sd=*doc.stableDiffusionMetadata;
        result["prompt"]=vm::Value(sd.positivePrompt);result["negativePrompt"]=vm::Value(sd.negativePrompt);
        if (sd.batchSize) result["batchSize"]=vm::Value(static_cast<std::uint64_t>(*sd.batchSize));
        if (sd.clipSkip) result["clipSkip"]=vm::Value(static_cast<std::uint64_t>(*sd.clipSkip));
        if (!sd.samplingPasses.empty()) {
            const auto &pass=sd.samplingPasses.front();
            if (pass.seed) result["seed"]=vm::Value(*pass.seed);
            if (pass.steps) result["steps"]=vm::Value(static_cast<std::uint64_t>(*pass.steps));
            if (pass.cfgScale) result["cfgScale"]=vm::Value(*pass.cfgScale);
            if (pass.denoiseStrength) result["denoise"]=vm::Value(*pass.denoiseStrength);
            result["sampler"]=vm::Value(pass.samplerName);result["scheduler"]=vm::Value(pass.scheduler);
        }
        for (const auto &resource:sd.models) {
            const auto role=vm::lower(resource.role);
            if (role=="vae") result["vae"]=vm::Value(resource.name);
            else if (!vm::has(vm::Value(result),"modelName")) {
                result["modelName"]=vm::Value(resource.name);result["modelHash"]=vm::Value(resource.hash);
            }
        }
        std::string loras;
        for (const auto &lora:sd.loras) {if (!loras.empty()) loras+=", ";loras+=lora.name;}
        if (!loras.empty()) result["lora"]=vm::Value(std::move(loras));
    }
    return vm::Value(std::move(result));
}
}

ProgressDocumentReader makeProgressDocumentReader(ii::runtime::EventLoop::Sender sender,
    std::function<bool(std::function<void()>)> submit) {
    return [sender=std::move(sender),submit=std::move(submit)](std::string path,std::function<void(vm::Value)> complete) {
        if (!submit || !submit([sender,path=std::move(path),complete]() mutable {
            vm::Value result;
            try {
                if (const auto nativePath=ii::core::path_from_utf8(path);nativePath) {
                    if (auto opened=native::openCanvasFile(*nativePath);opened) result=documentProjection(*opened);
                }
            } catch (...) {}
            (void)sender.post([complete=std::move(complete),result=std::move(result)]() mutable {complete(std::move(result));});
        })) complete({});
    };
}
void ProgressThumbnail::select() {if (auto value=owner.lock()) value->selectThumbnail(key,preview);}

std::shared_ptr<GenerationReviewWorkspace> GenerationReviewWorkspace::create(std::shared_ptr<Session> session,
    std::shared_ptr<QueueModel> queue,std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> images,
    std::shared_ptr<failure::FailureDetailsModel> failure,GalleryConfigure configure,std::function<void()> back,
    std::shared_ptr<ReviewPlaybackPort> playback,Source composer,std::shared_ptr<home::HomeComposerPanelModel> composerModel,
    ProgressDocumentReader reader) {
    if (!session || !queue || !failure) throw std::invalid_argument("Generation review requires its session, queue and failure view");
    // This workspace presents the whole generation session, regardless of
    // a filter left by another review presentation.
    session->setJobFilter({});session->setFilter("all");session->setSort("arrival");
    auto model=std::make_shared<GenerationReviewWorkspace>();
    model->session_=std::move(session);model->queue_=std::move(queue);model->back_=std::move(back);
    model->failure=std::move(failure);model->reader_=std::move(reader);model->composerView=std::move(composer);
    model->configure_=std::move(configure);
    model->composerModel_=std::move(composerModel);
    const auto &tokens=lvui::default_style_tokens();
    const auto header=tokens.number("Metric.size22"),spacing=tokens.number("Metric.space8");
    if (!header || !spacing) throw std::runtime_error("LVUI generation layout metrics are unavailable");
    model->headerHeight_=*header;model->verticalGap_=*spacing;
    model->gallery=ReviewGalleryModel::create(model->session_);
    if (model->configure_) model->configure_(model->gallery);
    model->galleryView=ii::gui::compiled_view_source([session=model->session_,configure=model->configure_](ii::gui::WidgetBuilder &builder) {
        return buildReviewGallery(builder,{},configure,session);
    });
    model->media=ReviewMediaModel::create(defaultReviewMediaStrings());
    if (playback) if (auto attached=model->media->setPlayback(std::move(playback));!attached) throw std::runtime_error(attached.error().message);
    model->mediaView=ii::gui::compiled_view_source([media=model->media,images](ii::gui::WidgetBuilder &builder) {
        return buildReviewMedia(builder,{},media,images);
    });
    model->failureView=ii::gui::compiled_view_source([failure=model->failure](ii::gui::WidgetBuilder &builder) {
        return dreamscapes::failure::buildFailureDetails(builder,{},failure);
    });
    model->start();return model;
}
GenerationReviewWorkspace::~GenerationReviewWorkspace() {
    observer_.reset();observations_.clear();jobObservations_.clear();
    if (media && media->active()) try {media->close();} catch (...) {}
}
void GenerationReviewWorkspace::start() {
    const std::weak_ptr<GenerationReviewWorkspace> weak=shared_from_this();
    observer_=std::make_shared<ChangePort>([weak](const Change &) {if (auto self=weak.lock()) self->refresh();});
    if (auto observed=session_->observe(observer_);!observed) throw std::runtime_error(observed.error().message);
    const auto changed=[weak](const auto &,std::uint64_t) {if (auto self=weak.lock()) self->refresh();};
    observations_.push_back(queue_->runningSummary.observe(changed));observations_.push_back(queue_->queuedSummary.observe(changed));
    observations_.push_back(queue_->completedSummary.observe(changed));observations_.push_back(queue_->previewSource.observe(changed));
    observations_.push_back(queue_->previewVisible.observe(changed));
    observations_.push_back(queue_->items.observe([weak](const auto &,std::uint64_t) {if (auto self=weak.lock()) self->rebindQueue();}));
    (void)showComposer.set(bool(composerView) && bool(composerModel_));
    if (composerModel_) {
        observations_.push_back(composerModel_->requestedHeight.observe([weak](double height,std::uint64_t) {
            if (auto self=weak.lock()) {(void)self->composerHeight.set(height);self->updateHeights();}
        }));
        (void)composerHeight.set(composerModel_->requestedHeight.get());
    }
    rebindQueue();
}
void GenerationReviewWorkspace::rebindQueue() {
    jobObservations_.clear();const std::weak_ptr<GenerationReviewWorkspace> weak=shared_from_this();
    const auto changed=[weak](const auto &,std::uint64_t) {if (auto self=weak.lock()) self->refresh();};
    for (const auto &item:queue_->items.get()) {
        jobObservations_.push_back(item->detail.observe(changed));jobObservations_.push_back(item->stateLabel.observe(changed));
        jobObservations_.push_back(item->isRunning.observe(changed));
        jobObservations_.push_back(item->canCancel.observe(changed));jobObservations_.push_back(item->canInspectFailure.observe(changed));
    }
    refresh();
}
void GenerationReviewWorkspace::refresh() {
    if (refreshing_) {pending_=true;return;}
    refreshing_=true;
    do {
        pending_=false;
        (void)runningSummary.set(queue_->runningSummary.get());(void)queuedSummary.set(queue_->queuedSummary.get());
        auto complete=queue_->completedSummary.get();
        if (complete.starts_with("Completed")) complete.replace(0,9,"Complete");
        (void)completedSummary.set(std::move(complete));
        const auto count=session_->visibleCount();(void)resultCount.set(std::to_string(count)+(count==1?" result":" results"));
        (void)hasResults.set(session_->totalCount()>0);
        const bool preview=queue_->previewVisible.get() && (previewSelected_ || session_->selectedCount()==0);
        if (!queue_->previewVisible.get()) previewSelected_=false;
        std::unordered_map<std::string,std::shared_ptr<ProgressThumbnail>> previous;
        for (auto &item:thumbnails.get()) previous.emplace(item->token,item);
        std::vector<std::shared_ptr<ProgressThumbnail>> next;
        auto add=[&](std::string token,std::string key,std::string source,std::string placeholder,bool isPreview,bool selected) {
            if (source.empty() && isPreview) return;
            auto found=previous.find(token);auto item=found==previous.end()?std::make_shared<ProgressThumbnail>():found->second;
            item->token=std::move(token);item->key=std::move(key);item->placeholder=std::move(placeholder);
            (void)item->hasImage.set(!source.empty());(void)item->source.set(std::move(source));item->preview=isPreview;
            item->owner=weak_from_this();(void)item->selected.set(selected);next.push_back(std::move(item));
        };
        if (queue_->previewVisible.get()) add("live-preview",{},queue_->previewSource.get(),{},true,preview);
        for (std::size_t index=count;index>0;--index) if (auto row=session_->rowAt(static_cast<int>(index-1));row) {
            auto &token=thumbnailTokens_[row->key];
            if (token.empty()) token="result-"+std::to_string(++nextThumbnailToken_);
            add(token,row->key,vm::text(row->thumbnail),row->mediaType=="Video"?"Video · no poster":"Preview unavailable",
                false,!preview && row->focused);
        }
        (void)thumbnails.set(std::move(next));
        std::shared_ptr<QueueItem> running,failed;
        for (const auto &item:queue_->items.get()) {
            if (!running && item->isRunning.get()) running=item;
            if (item->canInspectFailure.get()) failed=item;
        }
        (void)hasFailure.set(bool(failed));(void)canCancel.set(running && running->canCancel.get());
        auto entry=session_->focusedEntry();
        const auto row=session_->rowAt(session_->focusedIndex());
        const auto mediaType=vm::text(vm::get(entry,"mediaType"),"Image");
        auto source=preview?queue_->previewSource.get():first(entry,{"imageSource","thumbnailSource","previewSource"});
        const bool video=!preview && mediaType=="Video";
        const auto videoPath=video?vm::text(vm::get(entry,"path")):std::string{};
        const bool hasResult=bool(row);
        (void)showMedia.set(!source.empty() || (video && !videoPath.empty()));
        if (auto updated=media->setResult(video,source,videoPath);!updated) {
            (void)media->error.set(updated.error().message);(void)media->hasError.set(true);
        }
        (void)title.set(preview?"Generating preview":hasResult?row->title:running?"Generating":"Generation");
        std::string resultState="Result";
        const auto jobId=first(entry,{"jobId","id"});
        for (const auto &item:queue_->items.get()) if (item->id==jobId && !jobId.empty()) {resultState=item->stateLabel.get();break;}
        (void)status.set(preview?"Running":hasResult?resultState+" · "+mediaType:std::string{});
        (void)emptyStatus.set(hasResult && !preview?"Preview unavailable":
            running?(running->detail.get().empty()?"Generating…":running->detail.get()):
            queue_->queued.get()?"Queued":failed?"Generation failed":"No generated results yet");
        auto typeLabel=hasResult && !preview?mediaType:std::string{};
        std::ranges::transform(typeLabel,typeLabel.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
        (void)assetType.set(std::move(typeLabel));
        (void)footer.set(preview?"Live preview":hasResult?"Selected result · "+mediaType+
            (dimensions(entry).empty()?std::string{}:" · "+dimensions(entry)):std::string{});
        const auto positionValue=hasResult?std::to_string(session_->focusedIndex()+1)+" of "+std::to_string(count)+" results":std::string{};
        (void)position.set(positionValue);
        const auto key=preview?std::string{}:session_->focusedKey();
        requestDocument(preview?vm::Value{}:entry,key);
        refreshDetails(preview?vm::Value{}:entry,documentInfo_);
    } while (pending_);
    refreshing_=false;
}
void GenerationReviewWorkspace::requestDocument(const vm::Value &entry,const std::string &key) {
    const auto path=linkedPath(entry);
    if (key==documentKey_ && path==documentPath_) return;
    documentKey_=key;documentPath_=path;documentInfo_={};documentLoading_=!path.empty() && bool(reader_);const auto request=++documentRequest_;
    if (path.empty() || !reader_) return;
    const std::weak_ptr<GenerationReviewWorkspace> weak=shared_from_this();
    reader_(path,[weak,request,key,path](vm::Value value) {
        if (auto self=weak.lock();self && self->documentRequest_==request && self->documentKey_==key && self->documentPath_==path) {
            self->documentInfo_=std::move(value);self->documentLoading_=false;self->refresh();
        }
    });
}
void GenerationReviewWorkspace::refreshDetails(const vm::Value &entry,const vm::Value &doc) {
    std::vector<std::shared_ptr<ProgressDetail>> rows;
    const auto add=[&](std::string key,std::string label,std::string value={},bool section=false,bool multiline=false) {
        rows.push_back(std::make_shared<ProgressDetail>(ProgressDetail{std::move(key),std::move(label),std::move(value),section,multiline}));
    };
    if (vm::object(entry).empty()) {(void)details.set(std::move(rows));return;}
    const auto value=[&](std::initializer_list<std::string_view> names) {
        auto found=first(entry,names);if (found.empty()) found=first(doc,names);return recorded(std::move(found));
    };
    add("asset","ASSET",{},true);add("name","Name",value({"displayName","name"}));
    if (!documentPath_.empty()) add("linked","Linked document",documentPath_);
    add("generation","GENERATION",{},true);
    add("model","Model",value({"modelName","model"}));add("hash","Model hash",value({"modelHash"}));
    add("vae","VAE",value({"vae"}));add("lora","LoRA",value({"lora"}));
    // A requested random seed is not a resolved seed. Only the output or an
    // explicit detached document record may assert the actual seed.
    auto seed=scalar(vm::get(entry,"seed"));if (seed.empty()) seed=scalar(vm::get(doc,"seed"));
    add("seed","Seed",recorded(std::move(seed)));add("steps","Steps",value({"steps"}));
    add("cfg","CFG scale",value({"cfgScale"}));add("sampler","Sampler",value({"sampler","samplerName"}));
    add("scheduler","Scheduler",value({"scheduler"}));add("denoise","Denoise",value({"denoise","denoiseStrength"}));
    add("clip","CLIP skip",value({"clipSkip"}));add("batch","Batch size",value({"batchSize","outputCount"}));
    add("time","Generation time",value({"generationTime"}));
    add("prompt","PROMPT",value({"prompt","positivePrompt"}),false,true);
    add("negative","NEGATIVE PROMPT",value({"negativePrompt"}),false,true);
    add("graphics","GRAPHIC",{},true);add("dimensions","Dimensions",recorded(dimensions(entry)));
    add("ratio","Aspect ratio",recorded(ratio(entry)));add("pixel","Pixel aspect",value({"pixelAspect"}));
    add("color","Color model",value({"colorModel"}));add("depth","Bit depth",value({"bitDepth"}));
    add("working","Working profile",value({"workingProfile"}));add("preview","Preview profile",value({"previewProfile"}));
    add("print","Print resolution",value({"printResolution"}));
    if (vm::text(vm::get(entry,"mediaType"))=="Video") {
        add("fps","Frame rate",value({"fps"}));add("videoDuration","Video duration",value({"duration"}));
    }
    if (!documentPath_.empty()) {
        const auto documentValue=[&](std::string_view key) {
            if (documentLoading_) return std::string("Reading…");
            if (vm::object(doc).empty()) return std::string("Unavailable");
            return recorded(field(doc,key));
        };
        add("document","LINKED DOCUMENT · IISC",{},true);
        add("documentStatus","Status",documentLoading_?"Reading…":vm::object(doc).empty()?"Unavailable":"Available");
        add("format","Format",documentValue("format"));add("canvas","Canvas",documentValue("canvas"));
        add("layers","Layers / Assets",documentValue("layersAssets"));add("artboards","Artboards",documentValue("artboards"));
        add("timeline","Timeline",documentValue("timeline"));add("generationData","Generation data",documentValue("generationData"));
        add("revision","Storage revision",documentValue("storageRevision"));
    }
    (void)details.set(std::move(rows));
}
void GenerationReviewWorkspace::selectThumbnail(const std::string &key,bool preview) {
    if (preview) {previewSelected_=true;refresh();if (compact.get()) setCompactPanel(0);return;}
    const auto index=session_->indexForKey(key);if (index<0) return;
    previewSelected_=false;session_->selectAt(index);if (compact.get()) setCompactPanel(0);
}
void GenerationReviewWorkspace::inspectFailure() {
    for (auto it=queue_->items.get().rbegin();it!=queue_->items.get().rend();++it)
        if ((*it)->canInspectFailure.get()) {(*it)->inspectFailure();return;}
}
void GenerationReviewWorkspace::cancelRunning() {
    for (const auto &item:queue_->items.get()) if (item->isRunning.get() && item->canCancel.get()) {item->cancel();return;}
}
void GenerationReviewWorkspace::sizeChanged(double w,double h,double queue,double inspector,double minimum,double gap,double inset) {
    if (!std::isfinite(w)||!std::isfinite(h)||!std::isfinite(queue)||!std::isfinite(inspector)||!std::isfinite(minimum)||
        !std::isfinite(gap)||!std::isfinite(inset)||w<0||h<0||w>8192||h>8192||queue<=0||inspector<=0||minimum<=0||gap<0||inset<0) return;
    lastWidth_=w;lastHeight_=h;lastQueue_=queue;lastInspector_=inspector;lastMinimum_=minimum;lastGap_=gap;lastInset_=inset;
    const bool narrow=w<queue+inspector+minimum+2*gap;
    const bool hasQueue=!narrow || compactPanel_==1,hasInspector=!narrow || compactPanel_==2,hasCenter=!narrow || compactPanel_==0;
    const auto queueSize=narrow?std::max(1.0,w):queue,inspectorSize=narrow?std::max(1.0,w):inspector;
    const auto center=narrow?std::max(1.0,w):std::max(1.0,w-queue-inspector-2*gap);
    (void)width.set(w);(void)height.set(h);(void)queueWidth.set(queueSize);(void)inspectorWidth.set(inspectorSize);(void)galleryWidth.set(center);
    (void)queueContentWidth.set(std::max(1.0,queueSize-2*inset));(void)centerContentWidth.set(std::max(1.0,center-2*inset));
    (void)inspectorContentWidth.set(std::max(1.0,inspectorSize-2*inset));
    (void)thumbnailHeight.set(std::max(1.0,(queueSize-2*inset)*216.0/234.0));
    (void)compact.set(narrow);(void)showQueue.set(hasQueue);(void)showInspector.set(hasInspector);(void)showCenter.set(hasCenter);
    updateHeights();
    if (media && media->active()) (void)media->setVisible(w>0 && h>0 && hasCenter && !reviewingAll.get());
    if (w>0 && h>0) (void)failure->setViewport(w,h);
}
void GenerationReviewWorkspace::updateHeights() {
    const bool hasComposer=showComposer.get();
    const auto used=headerHeight_+(hasComposer?composerHeight.get()+2*verticalGap_:verticalGap_);
    const auto body=std::max(1.0,lastHeight_-used);
    (void)bodyHeight.set(body);
    (void)stageHeight.set(std::max(1.0,body-2*lastInset_-2*headerHeight_-2*lastGap_));
}
void GenerationReviewWorkspace::setCompactPanel(int panel) {
    if (panel<0 || panel>2) return;
    compactPanel_=panel;
    if (lastQueue_>0) sizeChanged(lastWidth_,lastHeight_,lastQueue_,lastInspector_,lastMinimum_,lastGap_,lastInset_);
}
void GenerationReviewWorkspace::toggleGallery() {
    if (!reviewingAll.get() && !hasResults.get()) return;
    const bool next=!reviewingAll.get();
    if (!next) {
        session_->setJobFilter({});session_->setFilter("all");session_->setSort("arrival");
        if (configure_) configure_(gallery);
    }
    (void)reviewingAll.set(next);(void)viewModeLabel.set(next?"Progress":"Review all");
    if (media && media->active()) (void)media->setVisible(!next && showCenter.get() && lastWidth_>0 && lastHeight_>0);
}
void GenerationReviewWorkspace::back() {if (auto action=back_) action();}
ii::core::Result<void> buildGenerationReviewWorkspace(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
    std::shared_ptr<GenerationReviewWorkspace> model,std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> images) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Generation review workspace has no model");
    auto factories=lvui::native::BackendFactories{}.with<NativeGenerationReviewWorkspaceBackend>([model] {
        return NativeGenerationReviewWorkspaceBackend(model);
    });
    return lvui_generated::NativeGenerationReviewWorkspace::build(builder,parent,[images=std::move(images)](auto &scope) {
        (void)scope.image_services->resolver.set(images);
    },nullptr,factories);
}
}
std::function<void(double,double)> NativeGenerationReviewWorkspaceBackend::sizeHandler(double queue,double inspector,double minimum,double gap,double inset) {
    const std::weak_ptr<Model> weak=model;
    return [weak,queue,inspector,minimum,gap,inset](double width,double height) {
        if (auto owner=weak.lock()) owner->sizeChanged(width,height,queue,inspector,minimum,gap,inset);
    };
}
