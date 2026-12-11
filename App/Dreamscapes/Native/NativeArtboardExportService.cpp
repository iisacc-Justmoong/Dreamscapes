#include "NativeArtboardExportService.h"
#include "NativeArtboardExport.h"
#include <iiFileProvider>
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
struct ExportResult final {std::vector<std::string> written;std::string error;};
// The worker is the only owner of file-write authority. Each create is atomic
// and exclusive; prior successful paths are returned on any later failure.
ExportResult exportFiles(const iiSharedCanvas::Document &document,iiSharedCanvas::FrameIndex frame,
                         const std::vector<std::string> &ids,const fs::path &directory,
                         const std::shared_ptr<std::atomic_bool> &canceled,const ArtboardExportOptions &options) {
    ExportResult result;
    if (canceled->load()) {result.error="Export canceled";return result;}
    auto encoded=renderArtboardExports(document,frame,ids,options);
    if (!encoded) {result.error=encoded.error().message;return result;}
    for (const auto &file:*encoded) {
        if (canceled->load()) {result.error="Export canceled";return result;}
        const auto destination=directory/pathFrom(file.filename);
        try {
            iiFileProvider::native::File::create(destination,
                std::string_view(reinterpret_cast<const char *>(file.bytes.data()),file.bytes.size()));
            result.written.push_back(utf8(destination));
        } catch (const std::exception &error) {
            result.error=std::string("Cannot export ")+file.filename+": "+error.what();return result;
        } catch (...) {result.error=std::string("Cannot export ")+file.filename;return result;}
    }
    return result;
}
}
struct ArtboardExportService::Request final {
    std::shared_ptr<const iiSharedCanvas::Document> snapshot;
    iiSharedCanvas::FrameIndex frame;
    std::vector<std::string> ids;
    ArtboardExportOptions options;
};
struct ArtboardExportService::Bridge final {
    struct Completion final {std::uint64_t id;ExportResult result;};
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
    if (document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"Export is unavailable in view-only mode");
    if (!active_ || !picker_) return ii::core::fail(ErrorCode::unsupported,"Export destination is unavailable");
    if (busy.get()) return ii::core::fail(ErrorCode::busy,"An export is already running");
    auto snapshot=document_->snapshot();
    if (!snapshot || ids.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Select at least one artboard");
    if (options.format==ArtboardExportFormat::mp4 && (ids.size()!=1 || !videoExportAvailable()))
        return ii::core::fail(ErrorCode::unsupported,"Select one artboard and an available video encoder");
    std::set<std::string,std::less<>> unique;
    for (const auto &id:ids) if (id.empty() || !iiSharedCanvas::findArtboard(*snapshot,id) || !unique.insert(id).second)
        return ii::core::fail(ErrorCode::invalid_argument,"An export artboard is missing or duplicated");
    const auto frame=document_->frame.get();
    if (frame<0 || std::uint64_t(frame)>=snapshot->timeline.frameCount)
        return ii::core::fail(ErrorCode::out_of_range,"The selected frame is unavailable");
    if (next_==std::numeric_limits<std::uint64_t>::max()) return ii::core::fail(ErrorCode::out_of_range,"Export identity exhausted");
    Request request{std::move(snapshot),static_cast<iiSharedCanvas::FrameIndex>(frame),std::move(ids),std::move(options)};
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
        auto result=exportFiles(*request.snapshot,request.frame,request.ids,directory,canceled,request.options);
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
