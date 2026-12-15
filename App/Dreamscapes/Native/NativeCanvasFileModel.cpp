#include "NativeCanvasFileModel.h"
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace dreamscapes::native {
using ii::core::ErrorCode;
struct CanvasFileModel::Request final {
    enum class Action { Open,Import,ImportVideo,ImportArtboard,ImportArtboardVideo,Save,SaveAs } action=Action::Open;
    std::uint64_t id=0,generation=0,revision=0;
    std::optional<std::uint64_t> targetGeneration;
    std::string artboard;
    iiSharedCanvas::FrameIndex start=0;
    std::filesystem::path path;
    std::filesystem::path stagingRoot;
    std::optional<CanvasFileVersion> version;
    std::shared_ptr<const iiSharedCanvas::Document> snapshot;
    DocumentMediaRead media;
    Resolve resolve;
};
struct CanvasFileModel::Bridge final {
    struct Completion final {Request request; ii::core::Result<CanvasFileResult> result;};
    std::mutex mutex;
    std::optional<Completion> completion;
    ii::runtime::EventLoop::Sender sender;
    ii::runtime::TaskToken wake;
    bool closed=false;
};
CanvasFileModel::CanvasFileModel(std::shared_ptr<DocumentSession> document,ii::runtime::EventLoop::Sender sender,Submit submit,
    std::filesystem::path stagingRoot)
    : document_(std::move(document)),sender_(std::move(sender)),submit_(std::move(submit)),stagingRoot_(std::move(stagingRoot)) {
    if (!document_ || !submit_) throw std::invalid_argument("Canvas file model requires a document and worker");
}
std::shared_ptr<CanvasFileModel> CanvasFileModel::create(std::shared_ptr<DocumentSession> document,
    ii::runtime::EventLoop &loop,Submit submit,std::filesystem::path stagingRoot) {
    auto value=std::shared_ptr<CanvasFileModel>(new CanvasFileModel(std::move(document),loop.sender(),std::move(submit),std::move(stagingRoot)));
    value->start(); return value;
}
void CanvasFileModel::start() {
    const std::weak_ptr<CanvasFileModel> weak=shared_from_this();
    auto admitted=sender_.on_signal([weak]{if (auto value=weak.lock()) value->deliver();});
    if (!admitted) throw std::runtime_error("Cannot register canvas file completion");
    wake_=admitted.token;
    bridge_=std::make_shared<Bridge>(); bridge_->sender=sender_; bridge_->wake=wake_;
    identityObserver_=document_->documentGeneration.observe([weak](const auto &,std::uint64_t){
        if (auto value=weak.lock()) {value->version_.reset(); (void)value->path.set({}); value->refresh();}
    });
    auto changed=[weak](const auto &,std::uint64_t){if (auto value=weak.lock()) value->refresh();};
    dirtyObserver_=document_->dirty.observe(changed); documentObserver_=document_->hasDocument.observe(changed);
    accessObserver_=document_->readOnly.observe([weak](bool restricted,std::uint64_t) {
        if (auto value=weak.lock()) {
            if (restricted && value->writing_) value->openStop_.request_stop();
            value->refresh();
        }
    });
    refresh();
}
CanvasFileModel::~CanvasFileModel() {if (active_ && owner_==std::this_thread::get_id()) try {close();} catch (...) {}}
std::optional<CanvasFileVersion> CanvasFileModel::version() const {
    return active_ && owner_==std::this_thread::get_id()?version_:std::nullopt;
}
ii::core::Result<void> CanvasFileModel::writable() const {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Canvas files require their owner thread");
    if (!active_) return ii::core::fail(ErrorCode::closed,"Canvas file model is closed");
    return {};
}
void CanvasFileModel::refresh() {
    const bool available=active_ && !busy.get() && document_->hasDocument.get() && !document_->readOnly.get();
    (void)canSaveAs.set(available);
    (void)canSave.set(available && document_->dirty.get() && version_ && version_->working);
}
ii::core::Result<void> CanvasFileModel::open(std::filesystem::path pathValue,Resolve resolve) {
    if (auto valid=writable(); !valid) return valid;
    if (document_->hasDocument.get() && document_->dirty.get())
        return ii::core::fail(ErrorCode::busy,"Save the current canvas before opening another");
    if (!supportsCanvasInput(pathValue)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute canvas, image or video file path");
    if (isCanvasVideo(pathValue) && !videoImportAvailable())
        return ii::core::fail(ErrorCode::unsupported,"Video import is unavailable");
    Request request; request.action=isCanvasVideo(pathValue)?Request::Action::ImportVideo:
        isCanvasImage(pathValue)?Request::Action::Import:Request::Action::Open;
    request.path=std::move(pathValue);
    request.resolve=std::move(resolve);
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::openGeneratedVideo(std::filesystem::path pathValue,Resolve resolve) {
    if (auto valid=writable(); !valid) return valid;
    if (document_->hasDocument.get() && document_->dirty.get())
        return ii::core::fail(ErrorCode::busy,"Save the current canvas before opening another");
    if (!videoImportAvailable()) return ii::core::fail(ErrorCode::unsupported,"Generated video import is unavailable");
    if (!isCanvasVideo(pathValue)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute supported generated video path");
    Request request;request.action=Request::Action::ImportVideo;request.path=std::move(pathValue);request.resolve=std::move(resolve);
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::applyArtboardImage(std::filesystem::path pathValue,std::uint64_t generation,
    std::string artboard,Resolve resolve) {
    if (auto valid=writable();!valid)return valid;
    if (!isCanvasImage(pathValue) || artboard.empty())
        return ii::core::fail(ErrorCode::invalid_argument,"Choose a supported generated image and target artboard");
    if (!document_->hasDocument.get() || document_->documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The generation target document is no longer open");
    Request request;request.action=Request::Action::ImportArtboard;request.path=std::move(pathValue);
    request.targetGeneration=generation;request.artboard=std::move(artboard);request.resolve=std::move(resolve);
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::applyArtboardVideo(std::filesystem::path pathValue,std::uint64_t generation,
    std::string artboard,iiSharedCanvas::FrameIndex start,Resolve resolve) {
    if (auto valid=writable();!valid)return valid;
    if (!videoImportAvailable()) return ii::core::fail(ErrorCode::unsupported,"Generated video import is unavailable");
    if (!isCanvasVideo(pathValue) || artboard.empty())
        return ii::core::fail(ErrorCode::invalid_argument,"Choose a supported generated video and target artboard");
    if (!document_->hasDocument.get() || document_->documentGeneration.get()!=generation)
        return ii::core::fail(ErrorCode::cancelled,"The generation target document is no longer open");
    if (!document_->document() || start>=document_->document()->timeline.frameCount)
        return ii::core::fail(ErrorCode::out_of_range,"Video start is outside the document timeline");
    Request request;request.action=Request::Action::ImportArtboardVideo;request.path=std::move(pathValue);
    request.targetGeneration=generation;request.artboard=std::move(artboard);request.start=start;request.resolve=std::move(resolve);
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::save() {
    if (auto valid=writable(); !valid) return valid;
    if (document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"This canvas is open in view-only mode");
    if (!version_ || !version_->working || !document_->hasDocument.get())
        return ii::core::fail(ErrorCode::unsupported,"Choose a new file for this canvas");
    Request request; request.action=Request::Action::Save; request.version=version_;
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::saveAs(std::filesystem::path pathValue) {
    if (auto valid=writable(); !valid) return valid;
    if (document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"This canvas is open in view-only mode");
    if (!document_->hasDocument.get()) return ii::core::fail(ErrorCode::closed,"No canvas document is open");
    Request request; request.action=Request::Action::SaveAs; request.path=std::move(pathValue);
    return submit(std::move(request));
}
ii::core::Result<void> CanvasFileModel::submit(Request request) {
    if (busy.get()) return ii::core::fail(ErrorCode::busy,"A canvas file operation is already running");
    if (next_==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Canvas file operation identity is exhausted");
    request.id=++next_; request.generation=request.targetGeneration.value_or(document_->documentGeneration.get()); request.revision=document_->revision.get();
    request.stagingRoot=stagingRoot_;
    const bool reading=request.action==Request::Action::Open || request.action==Request::Action::Import || request.action==Request::Action::ImportVideo ||
        request.action==Request::Action::ImportArtboard || request.action==Request::Action::ImportArtboardVideo;
    if (!reading && document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"This canvas is open in view-only mode");
    if (!reading) {request.snapshot=document_->snapshot();request.media=document_->media();}
    openStop_=std::stop_source{};writing_=!reading;
    current_=request.id; (void)busy.set(true); (void)error.set({});
    (void)status.set(request.action==Request::Action::ImportArtboard?"Applying generated image…":
        request.action==Request::Action::ImportArtboardVideo?"Applying generated video…":reading?"Opening canvas…":"Saving canvas…"); refresh();
    auto bridge=bridge_;
    bool accepted=false;
    try {
        accepted=submit_([bridge,request=std::move(request),stop=openStop_.get_token()]() mutable {
            ii::core::Result<CanvasFileResult> result=ii::core::fail(ErrorCode::failed,"Canvas file operation failed");
            try {
                // Revalidate the reference before the existing versioned read.
                bool prepared=true;
                if (request.resolve) {
                    auto location=request.resolve(stop);
                    prepared=location && *location==request.path && !stop.stop_requested();
                    if (!prepared) {
                        if (!location) result=std::unexpected(location.error());
                        else result=ii::core::fail(ErrorCode::busy,"The selected file changed before it could be opened");
                    }
                    request.resolve={};
                }
                if (prepared && stop.stop_requested()) result=ii::core::fail(ErrorCode::cancelled,"Canvas file operation was canceled");
                else if (prepared) switch (request.action) {
                case Request::Action::Open: result=openCanvasFile(request.path); break;
                case Request::Action::Import: result=importCanvasImage(request.path); break;
                case Request::Action::ImportVideo: result=importCanvasVideo(request.path,stop,request.stagingRoot); break;
                case Request::Action::ImportArtboard: result=importCanvasImage(request.path); break;
                case Request::Action::ImportArtboardVideo: result=importCanvasVideo(request.path,stop,request.stagingRoot); break;
                case Request::Action::Save: result=saveCanvasFile(*request.version,*request.snapshot,request.media); break;
                case Request::Action::SaveAs: result=createCanvasFile(request.path,*request.snapshot,request.media); break;
                }
            } catch (...) {result=ii::core::fail(ErrorCode::failed,"Canvas file operation failed",std::current_exception());}
            {
                std::lock_guard lock(bridge->mutex);
                if (bridge->closed) return;
                bridge->completion.emplace(Bridge::Completion{std::move(request),std::move(result)});
            }
            (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
        });
    } catch (...) {accepted=false;}
    if (!accepted) {
        current_=0; writing_=false; (void)busy.set(false); (void)status.set({});
        (void)error.set("Canvas file worker is unavailable"); refresh();
        return ii::core::fail(ErrorCode::busy,error.get());
    }
    return {};
}
void CanvasFileModel::deliver() {
    if (!active_) return;
    std::optional<Bridge::Completion> completed;
    {std::lock_guard lock(bridge_->mutex); completed=std::move(bridge_->completion); bridge_->completion.reset();}
    if (!completed || completed->request.id!=current_) return;
    current_=0;writing_=false;
    const auto finish=[this] {
        if (!active_) return;
        (void)busy.set(false);
        if (active_) refresh();
    };
    auto &request=completed->request; auto &result=completed->result;
    if (!result) {(void)status.set({}); (void)error.set(result.error().message); finish(); return;}
    const bool applying=request.action==Request::Action::ImportArtboard || request.action==Request::Action::ImportArtboardVideo;
    const bool reading=request.action==Request::Action::Open || request.action==Request::Action::Import || request.action==Request::Action::ImportVideo || applying;
    if (document_->documentGeneration.get()!=request.generation ||
        (reading && !applying && document_->revision.get()!=request.revision)) {
        if (applying) {(void)status.set({});(void)error.set("The generation target document is no longer open");finish();return;}
        (void)status.set(reading?"Open canceled because the canvas changed":
                         "Previous canvas was saved; the current canvas was not changed");
        finish(); return;
    }
    if (applying) {
        auto &assets=result->document.assets;
        const auto nativeName=request.path.filename().u8string();
        const auto name=std::string(nativeName.begin(),nativeName.end());
        if (request.action==Request::Action::ImportArtboardVideo) {
            auto *video=assets.size()==1?std::get_if<iiSharedCanvas::VideoAsset>(&assets.front()):nullptr;
            if (!video) {(void)status.set({});(void)error.set("The generated video could not be decoded");finish();return;}
            auto inserted=document_->insertGeneratedVideo(request.generation,request.artboard,std::move(*video),request.start,name,
                std::move(result->document.audioAssets),std::move(result->media));
            if (!inserted) {(void)status.set({});(void)error.set(inserted.error().message);finish();return;}
            (void)status.set("Generated video added to its artboard");
            if (auto handler=opened_) try {handler();} catch (...) {(void)error.set("Video applied, but navigation failed");}
            finish();return;
        }
        auto *image=assets.size()==1?std::get_if<iiSharedCanvas::RasterAsset>(&assets.front()):nullptr;
        if (!image) {(void)status.set({});(void)error.set("The generated image could not be decoded");finish();return;}
        auto inserted=document_->insertGeneratedImage(request.generation,request.artboard,std::move(image->pixels),
            name);
        if (!inserted) {(void)status.set({});(void)error.set(inserted.error().message);finish();return;}
        (void)status.set("Generated image added to its artboard");
        if (auto handler=opened_) try {handler();} catch (...) {(void)error.set("Image applied, but navigation failed");}
        finish();return;
    }
    if (reading) {
        const auto name=result->version.path.filename().u8string();
        const bool imported=request.action==Request::Action::Import || request.action==Request::Action::ImportVideo;
        if (auto attached=document_->attach(std::move(result->document),std::string(name.begin(),name.end()),imported,std::move(result->media)); !attached) {
            (void)status.set({}); (void)error.set(attached.error().message); finish(); return;
        }
        if (imported) {
            version_.reset();(void)path.set({});
            const auto label=request.action==Request::Action::ImportVideo?"Video imported":"Image imported";
            (void)status.set(result->warning.empty()?std::string(label)+"; save as a canvas":std::string(label)+"; "+result->warning);
        } else {
            version_=std::move(result->version);
            const auto text=version_->path.u8string(); (void)path.set(std::string(text.begin(),text.end()));
            (void)status.set("Canvas opened");
        }
        if (auto handler=opened_) try {handler();} catch (...) {
            (void)error.set("Canvas opened, but navigation failed");
        }
        finish();
        return;
    }
    version_=std::move(result->version);
    const auto text=version_->path.u8string(); (void)path.set(std::string(text.begin(),text.end()));
    auto acknowledged=document_->acknowledgeSave(request.generation,request.revision,*request.snapshot,std::move(result->document),std::move(result->media));
    if (!acknowledged) {
        (void)status.set("Canvas was saved"); (void)error.set(acknowledged.error().message); finish(); return;
    }
    if (request.action==Request::Action::SaveAs) {
        const auto name=version_->path.filename().u8string(); (void)document_->title.set(std::string(name.begin(),name.end()));
    }
    (void)status.set(*acknowledged?"Canvas saved":"Canvas saved; newer edits remain unsaved"); finish();
}
void CanvasFileModel::setOpenedHandler(std::function<void()> handler) {
    if (!writable()) return;
    opened_=std::move(handler);
}
void CanvasFileModel::reportError(std::string message) {
    if (!writable()) return;
    (void)status.set({}); (void)error.set(std::move(message));
}
void CanvasFileModel::close() {
    if (owner_!=std::this_thread::get_id()) throw std::logic_error("Canvas files require their owner thread");
    if (!active_) return;
    active_=false; current_=0; submit_={}; opened_={};
    openStop_.request_stop();
    identityObserver_={}; dirtyObserver_={}; documentObserver_={}; accessObserver_={};
    if (bridge_) {std::lock_guard lock(bridge_->mutex); bridge_->closed=true; bridge_->completion.reset();}
    (void)sender_.cancel(wake_); (void)busy.set(false); (void)canSave.set(false); (void)canSaveAs.set(false);
}
}
