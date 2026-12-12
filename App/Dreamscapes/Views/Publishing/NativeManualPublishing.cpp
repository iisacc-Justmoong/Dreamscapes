#include "NativeManualPublishing.h"
#include <iiFileProvider>
#include <mutex>
#include <optional>
#include <stdexcept>

namespace dreamscapes::publishing {
namespace {
using ii::core::ErrorCode;
namespace fs=std::filesystem;
struct CopyResult final {std::size_t completed=0,total=0;std::string error;};
CopyResult copyMedia(const std::vector<fs::path> &sources,const fs::path &directory,const std::shared_ptr<std::atomic_bool> &canceled) {
    CopyResult result;result.total=sources.size();
    for (std::size_t index=0;index<sources.size();++index) {
        if (canceled->load()) {result.error="Export canceled";break;}
        try {
            const auto destination=directory/("dreamscapes-canvas-"+std::to_string(index+1)+".png");
            const auto identity=iiFileProvider::ObjectSource::inspect(sources[index]);
            iiFileProvider::native::TemporaryDirectory temporary(directory);
            if (!temporary.isValid()) {result.error="Cannot prepare the destination folder";break;}
            iiFileProvider::ObjectSource snapshot(sources[index],temporary.path(),{},identity);
            if (canceled->load()) {result.error="Export canceled";break;}
            const auto saved=iiFileProvider::native::publishFile(snapshot.path(),destination,false);
            if (!saved.succeeded) {result.error="A destination already exists or could not be saved";break;}
            ++result.completed;
        } catch (...) {result.error="A media file could not be saved";break;}
    }
    return result;
}
}
struct ManualPublishing::Bridge final {
    struct Completion final {std::uint64_t generation;CopyResult result;};
    std::mutex mutex;std::optional<Completion> completion;
    ii::runtime::EventLoop::Sender sender;ii::runtime::TaskToken wake;bool closed=false;
};
ManualPublishing::ManualPublishing(ii::runtime::EventLoop::Sender sender,Submit submit,std::shared_ptr<native::DocumentSession> document)
    :sender_(std::move(sender)),submit_(std::move(submit)),document_(std::move(document)) {
    if (!submit_ || !document_) throw std::invalid_argument("Manual publishing requires a worker and document");
}
std::shared_ptr<ManualPublishing> ManualPublishing::create(ii::runtime::EventLoop &loop,Submit submit,std::shared_ptr<native::DocumentSession> document) {
    auto result=std::shared_ptr<ManualPublishing>(new ManualPublishing(loop.sender(),std::move(submit),std::move(document)));
    result->start();return result;
}
void ManualPublishing::start() {
    const std::weak_ptr<ManualPublishing> weak=shared_from_this();
    auto registered=sender_.on_signal([weak] {if (auto self=weak.lock()) self->deliver();});
    if (!registered) throw std::runtime_error("Cannot register manual export completion");
    wake_=registered.token;bridge_=std::make_shared<Bridge>();bridge_->sender=sender_;bridge_->wake=wake_;
    access_=document_->readOnly.observe([weak](bool restricted,std::uint64_t) {
        if (auto self=weak.lock();self && self->active_) {
            if (restricted && self->canceled_) self->canceled_->store(true);
            if (restricted && self->pending_) {++self->generation_;self->finish("Export unavailable in view-only mode");}
            (void)self->available.set(bool(self->picker_) && !restricted);
        }
    });
}
ManualPublishing::~ManualPublishing() {if (active_ && owner_==std::this_thread::get_id()) try {close();} catch (...) {}}
void ManualPublishing::setPicker(Picker value) {
    if (!active_ || owner_!=std::this_thread::get_id()) return;
    picker_=std::move(value);
    if (pending_) {++generation_;finish({});}
    (void)available.set(bool(picker_) && !document_->readOnly.get());
}
ii::core::Result<void> ManualPublishing::save(std::vector<fs::path> sources,std::shared_ptr<const void> lease) {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Manual export requires its owner thread");
    if (!active_ || !picker_ || document_->readOnly.get()) return ii::core::fail(ErrorCode::unsupported,"Manual export is unavailable");
    if (busy.get()) return ii::core::fail(ErrorCode::busy,"An export is already running");
    if (!lease || sources.empty() || sources.size()>256) return ii::core::fail(ErrorCode::invalid_argument,"Prepare publication images first");
    for (const auto &path:sources) if (!path.is_absolute() || path.extension()!=".png")
        return ii::core::fail(ErrorCode::invalid_argument,"Only prepared PNG images can be exported");
    const auto generation=++generation_;pending_=true;(void)busy.set(true);(void)status.set({});
    ii::gui::FileDialogOptions options;options.mode=ii::gui::FileDialogMode::directory;options.title="Choose a folder for publication images";
    const std::weak_ptr<ManualPublishing> weak=shared_from_this();auto picker=picker_;ii::core::Result<void> started;
    try {started=picker(std::move(options),[weak,generation,sources=std::move(sources),lease=std::move(lease)](auto selected) mutable {
        if (auto self=weak.lock()) self->picked(generation,std::move(sources),std::move(lease),std::move(selected));
    });} catch (...) {started=ii::core::fail(ErrorCode::failed,"Cannot open the export folder dialog");}
    if (!started && active_ && generation==generation_ && pending_) finish(started.error().message);
    return started;
}
void ManualPublishing::picked(std::uint64_t generation,std::vector<fs::path> sources,std::shared_ptr<const void> lease,
    ii::core::Result<ii::gui::FileDialogSelection> selected) {
    if (!active_ || owner_!=std::this_thread::get_id() || generation!=generation_ || !pending_) return;
    pending_=false;
    if (document_->readOnly.get()) {finish("Export unavailable in view-only mode");return;}
    if (!selected) {finish(selected.error().code==ErrorCode::cancelled?std::string{}:selected.error().message);return;}
    if (selected->canceled) {finish({});return;}
    if (selected->paths.size()!=1) {finish("Choose one destination folder");return;}
    auto decoded=ii::core::path_from_utf8(selected->paths.front());
    if (!decoded || !decoded->is_absolute() || decoded->lexically_normal()!=*decoded) {finish("Choose a valid destination folder");return;}
    auto canceled=std::make_shared<std::atomic_bool>(false);canceled_=canceled;auto bridge=bridge_;
    (void)status.set("Exporting publication images…");bool accepted=false;
    try {accepted=submit_([bridge,canceled,generation,sources=std::move(sources),directory=std::move(*decoded),lease=std::move(lease)] {
        (void)lease;auto result=copyMedia(sources,directory,canceled);
        {std::lock_guard lock(bridge->mutex);if (bridge->closed) return;bridge->completion.emplace(Bridge::Completion{generation,std::move(result)});}
        (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
    });} catch (...) {accepted=false;}
    if (!accepted) finish("Export worker is unavailable");
}
void ManualPublishing::deliver() {
    if (!active_) return;
    std::optional<Bridge::Completion> completion;
    {std::lock_guard lock(bridge_->mutex);completion=std::move(bridge_->completion);bridge_->completion.reset();}
    if (!completion || completion->generation!=generation_) return;
    const auto &result=completion->result;
    auto message="Saved "+std::to_string(result.completed)+" of "+std::to_string(result.total)+" images";
    if (!result.error.empty()) message+=" · "+result.error;
    else message+=" · Upload them on the platform to finish publishing";
    finish(std::move(message));
}
void ManualPublishing::finish(std::string message) {
    pending_=false;canceled_.reset();(void)status.set(std::move(message));(void)busy.set(false);
}
void ManualPublishing::close() {
    if (owner_!=std::this_thread::get_id()) throw std::logic_error("Manual publishing requires its owner thread");
    if (!active_) return;active_=false;++generation_;picker_={};submit_={};access_={};
    if (canceled_) canceled_->store(true);
    {std::lock_guard lock(bridge_->mutex);bridge_->closed=true;bridge_->completion.reset();}
    (void)sender_.cancel(wake_);(void)available.set(false);(void)busy.set(false);
}
}
