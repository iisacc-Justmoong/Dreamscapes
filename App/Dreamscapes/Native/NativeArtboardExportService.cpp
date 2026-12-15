#include "NativeArtboardExportService.h"
#include "NativeArtboardExport.h"
#include <iiFileProvider>
#include <iiFileProviderNativeDevice.h>
#include <algorithm>
#include <filesystem>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
namespace fs=std::filesystem;
fs::path pathFrom(std::string_view value) {
    std::u8string bytes;bytes.reserve(value.size());
    for (unsigned char byte:value) bytes.push_back(static_cast<char8_t>(byte));
    return fs::path(bytes);
}
std::string utf8(const fs::path &path) {const auto value=path.u8string();return {value.begin(),value.end()};}
}
ii::core::Result<void> validateArtboardExport(const iiSharedCanvas::Document &snapshot,
    const std::vector<ArtboardExportSelection> &selection,const ArtboardExportOptions &options) {
    if (selection.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Select at least one canvas");
    if (options.format!=ArtboardExportFormat::png && options.format!=ArtboardExportFormat::mp4)
        return ii::core::fail(ErrorCode::invalid_argument,"Unknown canvas export format");
    if (options.format==ArtboardExportFormat::mp4 && !videoExportAvailable())
        return ii::core::fail(ErrorCode::unsupported,"A video encoder is unavailable");
    if (options.numberedFiles && (!options.firstSequence || selection.size()-1>std::numeric_limits<std::size_t>::max()-options.firstSequence))
        return ii::core::fail(ErrorCode::out_of_range,"Export numbering is invalid");
    std::set<std::string,std::less<>> unique;
    for (const auto &item:selection) if (item.id.empty() || !iiSharedCanvas::findArtboard(snapshot,item.id) ||
        item.frame>=snapshot.timeline.frameCount || !unique.insert(item.id).second)
        return ii::core::fail(ErrorCode::invalid_argument,"An export canvas or frame is missing or duplicated");
    return {};
}
// The worker is the only owner of file-write authority. Each create is atomic
// and exclusive; prior successful paths are returned on any later failure.
ArtboardFileResult writeArtboardExports(const iiSharedCanvas::Document &document,const std::vector<ArtboardExportSelection> &selection,const fs::path &directory,
                                       const std::shared_ptr<std::atomic_bool> &canceled,const ArtboardExportOptions &options,
                                       const DocumentMediaRead &media) {
    ArtboardFileResult result;
    if (!canceled || !directory.is_absolute() || directory.lexically_normal()!=directory) {result.error="Choose an absolute export folder";return result;}
    if (auto valid=validateArtboardExport(document,selection,options);!valid) {result.error=valid.error().message;return result;}
    if (canceled->load()) {result.error="Export canceled";return result;}
    if (options.format==ArtboardExportFormat::mp4) {
        auto names=artboardExportFilenames(document,selection,options);
        if (!names) {result.error=names.error().message;return result;}
        for (std::size_t i=0;i<selection.size();++i) {
            if (canceled->load()) {result.error="Export canceled";return result;}
            const auto destination=directory/pathFrom((*names)[i]);
            try {
                iiFileProvider::native::AtomicSave staged;staged.open(destination);
                ArtboardVideoOutput sink{
                    [&](std::span<const std::uint8_t> bytes)->ii::core::Result<void> {
                        try {
                            std::size_t offset=0;
                            while (offset<bytes.size()) {
                                const auto remaining=std::min<std::size_t>(bytes.size()-offset,
                                    static_cast<std::size_t>(std::numeric_limits<std::int64_t>::max()));
                                const auto written=staged.device().write(
                                    reinterpret_cast<const char *>(bytes.data()+offset),static_cast<std::int64_t>(remaining));
                                if (written<=0 || static_cast<std::uint64_t>(written)>remaining)
                                    return ii::core::fail(ErrorCode::failed,"Cannot write the staged video");
                                offset+=static_cast<std::size_t>(written);
                            }
                            return {};
                        } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot write the staged video",std::current_exception());}
                    },
                    [&](std::uint64_t offset)->ii::core::Result<void> {
                        try {
                            if (offset>std::uint64_t(std::numeric_limits<std::int64_t>::max()) ||
                                !staged.device().seek(static_cast<std::int64_t>(offset)))
                                return ii::core::fail(ErrorCode::out_of_range,"Cannot seek in the staged video");
                            return {};
                        } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot seek in the staged video",std::current_exception());}
                    }};
                auto encoded=streamArtboardVideo(document,selection[i],options,sink,[&]{return canceled->load();},media);
                if (!encoded) {result.error=encoded.error().message;return result;}
                if (canceled->load()) {result.error="Export canceled";return result;}
                const auto published=staged.commit(false);
                if (!published.succeeded) {result.error="Cannot export "+(*names)[i]+": "+published.message;return result;}
                result.written.push_back(utf8(destination));
            } catch (const std::exception &error) {result.error="Cannot export "+(*names)[i]+": "+error.what();return result;}
              catch (...) {result.error="Cannot export "+(*names)[i];return result;}
        }
        return result;
    }
    auto write=[&](const EncodedArtboard &file) {
        if (canceled->load()) {result.error="Export canceled";return;}
        const auto destination=directory/pathFrom(file.filename);
        try {
            iiFileProvider::native::File::create(destination,
                std::string_view(reinterpret_cast<const char *>(file.bytes.data()),file.bytes.size()));
            result.written.push_back(utf8(destination));
        } catch (const std::exception &error) {result.error=std::string("Cannot export ")+file.filename+": "+error.what();}
          catch (...) {result.error=std::string("Cannot export ")+file.filename;}
    };
    if (options.numberedFiles) {
        for (std::size_t i=0;i<selection.size();++i) {
            if (canceled->load()) {result.error="Export canceled";return result;}
            auto itemOptions=options;itemOptions.firstSequence+=i;
            auto encoded=renderArtboardExports(document,std::vector<ArtboardExportSelection>{selection[i]},itemOptions,media);
            if (!encoded) {result.error=encoded.error().message;return result;}
            (void)write(encoded->front());if (!result.error.empty()) return result;
        }
    } else {
        auto encoded=renderArtboardExports(document,selection,options,media);
        if (!encoded) {result.error=encoded.error().message;return result;}
        for (const auto &file:*encoded) {(void)write(file);if (!result.error.empty()) return result;}
    }
    return result;
}
struct ArtboardExportService::Request final {
    std::shared_ptr<const iiSharedCanvas::Document> snapshot;
    std::vector<ArtboardExportSelection> selection;
    ArtboardExportOptions options;
    DocumentMediaRead media;
};
struct ArtboardExportService::Bridge final {
    struct Completion final {std::uint64_t id;ArtboardFileResult result;};
    std::mutex mutex;std::optional<Completion> completion;
    ii::runtime::EventLoop::Sender sender;ii::runtime::TaskToken wake;bool closed=false;
};
ArtboardExportService::ArtboardExportService(std::shared_ptr<DocumentSession> document,
    ii::runtime::EventLoop::Sender sender,CanvasFileModel::Submit submit)
    :document_(std::move(document)),sender_(std::move(sender)),submit_(std::move(submit)) {
    if (!document_ || !submit_) throw std::invalid_argument("Artboard export requires a document and worker");
}
std::shared_ptr<ArtboardExportService> ArtboardExportService::create(std::shared_ptr<DocumentSession> document,
    ii::runtime::EventLoop &loop,CanvasFileModel::Submit submit) {
    auto service=std::shared_ptr<ArtboardExportService>(new ArtboardExportService(std::move(document),loop.sender(),std::move(submit)));
    service->start();return service;
}
void ArtboardExportService::start() {
    const std::weak_ptr<ArtboardExportService> weak=shared_from_this();
    auto admitted=sender_.on_signal([weak]{if (auto service=weak.lock()) service->deliver();});
    if (!admitted) throw std::runtime_error("Cannot register export completion");
    wake_=admitted.token;bridge_=std::make_shared<Bridge>();bridge_->sender=sender_;bridge_->wake=wake_;
    accessObserver_=document_->readOnly.observe([weak](bool restricted,std::uint64_t) {
        if (auto service=weak.lock(); service && service->active_) {
            if (restricted && service->canceled_) service->canceled_->store(true);
            if (restricted && service->dialogPending_) service->finish("Export unavailable in view-only mode");
            (void)service->available.set(bool(service->picker_) && !restricted);
        }
    });
}
ArtboardExportService::~ArtboardExportService() {if (active_ && owner_==std::this_thread::get_id()) try {close();} catch (...) {}}
void ArtboardExportService::setPicker(Picker picker) {
    if (owner_!=std::this_thread::get_id() || !active_) return;
    picker_=std::move(picker);
    if (dialogPending_) {dialogPending_=false;current_=0;finish({});}
    (void)available.set(bool(picker_) && !document_->readOnly.get());
}
ii::core::Result<void> ArtboardExportService::exportSelected(std::vector<std::string> ids,ArtboardExportOptions options) {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Export requires its owner thread");
    const auto frame=document_->frame.get();
    if (frame<0) return ii::core::fail(ErrorCode::out_of_range,"The selected frame is unavailable");
    std::vector<ArtboardExportSelection> selection;selection.reserve(ids.size());
    for (auto &id:ids) selection.push_back({std::move(id),static_cast<iiSharedCanvas::FrameIndex>(frame)});
    return exportFrames(std::move(selection),std::move(options));
}
ii::core::Result<void> ArtboardExportService::exportFrames(std::vector<ArtboardExportSelection> selection,ArtboardExportOptions options) {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Export requires its owner thread");
    if (document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"Export is unavailable in view-only mode");
    if (!active_ || !picker_) return ii::core::fail(ErrorCode::unsupported,"Export destination is unavailable");
    if (busy.get()) return ii::core::fail(ErrorCode::busy,"An export is already running");
    auto snapshot=document_->snapshot();
    if (!snapshot) return ii::core::fail(ErrorCode::invalid_argument,"Select at least one canvas");
    if (auto valid=validateArtboardExport(*snapshot,selection,options);!valid) return valid;
    if (next_==std::numeric_limits<std::uint64_t>::max()) return ii::core::fail(ErrorCode::out_of_range,"Export identity exhausted");
    Request request{std::move(snapshot),std::move(selection),std::move(options),document_->media()};
    ii::gui::FileDialogOptions dialog;dialog.mode=ii::gui::FileDialogMode::directory;dialog.title="Choose export folder";
    const auto id=++next_;current_=id;dialogPending_=true;
    (void)written.set({});(void)status.set({});(void)busy.set(true);
    if (!active_ || current_!=id) return {};
    const std::weak_ptr<ArtboardExportService> weak=shared_from_this();auto picker=picker_;
    ii::core::Result<void> started;
    try {started=picker(std::move(dialog),[weak,id,request=std::move(request)](auto selected) mutable {
        if (auto service=weak.lock()) service->picked(id,std::move(request),std::move(selected));
    });} catch (...) {started=ii::core::fail(ErrorCode::failed,"Cannot open export folder picker",std::current_exception());}
    if (!started && active_ && current_==id && dialogPending_) finish(started.error().message);
    return started;
}
void ArtboardExportService::picked(std::uint64_t id,Request request,ii::core::Result<ii::gui::FileDialogSelection> selected) {
    if (owner_!=std::this_thread::get_id() || !active_ || current_!=id || !dialogPending_) return;
    dialogPending_=false;
    if (document_->readOnly.get()) {finish("Export unavailable in view-only mode");return;}
    if (!selected) {finish(selected.error().message);return;}
    if (selected->canceled) {finish({});return;}
    if (selected->paths.size()!=1 || selected->paths[0].find('\0')!=std::string::npos) {finish("Choose one export folder");return;}
    const auto directory=pathFrom(selected->paths[0]);
    if (!directory.is_absolute() || directory.lexically_normal()!=directory) {finish("Choose an absolute export folder");return;}
    auto bridge=bridge_;canceled_=std::make_shared<std::atomic_bool>(false);auto canceled=canceled_;
    (void)status.set("Exporting artboards…");
    if (!active_ || current_!=id || canceled->load()) return;
    bool accepted=false;
    try {accepted=submit_([bridge,canceled,id,request=std::move(request),directory] {
        auto result=writeArtboardExports(*request.snapshot,request.selection,directory,canceled,request.options,request.media);
        {std::lock_guard lock(bridge->mutex);if (bridge->closed) return;bridge->completion.emplace(Bridge::Completion{id,std::move(result)});}
        (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
    });} catch (...) {accepted=false;}
    if (!accepted && active_ && current_==id) finish("Export worker is unavailable");
}
void ArtboardExportService::deliver() {
    if (!active_) return;
    std::optional<Bridge::Completion> completion;
    {std::lock_guard lock(bridge_->mutex);completion=std::move(bridge_->completion);bridge_->completion.reset();}
    if (!completion || completion->id!=current_) return;
    auto &result=completion->result;
    const auto count=result.written.size();
    auto message=result.error.empty()?"Exported "+std::to_string(count)+" artboards":
        "Exported "+std::to_string(count)+" artboards. "+result.error;
    finish(std::move(message),std::move(result.written));
}
void ArtboardExportService::finish(std::string message,std::vector<std::string> paths) {
    if (!active_) return;
    current_=0;dialogPending_=false;canceled_.reset();
    (void)written.set(std::move(paths));(void)status.set(std::move(message));
    if (active_) (void)busy.set(false);
}
void ArtboardExportService::close() {
    if (owner_!=std::this_thread::get_id()) throw std::logic_error("Export requires its owner thread");
    if (!active_) return;
    active_=false;current_=0;dialogPending_=false;picker_={};submit_={};accessObserver_={};
    if (canceled_) canceled_->store(true);
    if (bridge_) {std::lock_guard lock(bridge_->mutex);bridge_->closed=true;bridge_->completion.reset();}
    (void)sender_.cancel(wake_);(void)available.set(false);(void)busy.set(false);
}
} // namespace dreamscapes::native
