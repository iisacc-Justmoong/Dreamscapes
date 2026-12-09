#include "NativeRemakeVideoReview.h"
#include "NativeRemakeVideoReview.generated.h"
#include "Dreamscapes/Views/Result/NativeReviewMediaView.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <type_traits>

namespace dreamscapes::native {
namespace {
// Converts request values without assuming whether a provider used numbers or
// strings. Missing and unrepresentable values are not presented as actual media metadata.
std::string requestText(const vm::Value &value) {
    return std::visit([](const auto &item)->std::string {
        using T=std::decay_t<decltype(item)>;
        if constexpr(std::is_same_v<T,std::string>) return item;
        else if constexpr(std::is_same_v<T,std::int64_t> || std::is_same_v<T,std::uint64_t> || std::is_same_v<T,double>) {
            char buffer[64];const auto converted=std::to_chars(buffer,buffer+sizeof(buffer),item);
            return converted.ec==std::errc{}?std::string(buffer,converted.ptr):std::string{};
        } else return {};
    },value.storage());
}
}
RemakeVideoReviewModel::RemakeVideoReviewModel(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<generation::Queue> queue,generation::Queue::Job job,std::shared_ptr<CanvasFileModel> files,
    Apply apply,std::function<void()> close,bool importAvailable,std::shared_ptr<review::ReviewPlaybackPort> playback)
    :document_(std::move(document)),queue_(std::move(queue)),job_(std::move(job)),files_(std::move(files)),
     apply_(std::move(apply)),close_(std::move(close)),importAvailable_(importAvailable) {
    if(!document_ || !queue_ || !job_ || !files_ || !apply_ || job_->request.media!="Video" || !job_->request.artboardTarget)
        throw std::invalid_argument("Video review requires a captured video job, document and file service");
    const auto seconds=requestText(vm::get(job_->request.parameters,"duration"));
    const auto fps=requestText(vm::get(job_->request.parameters,"fps"));
    (void)duration.set(seconds.empty() && fps.empty()?"Unavailable":
        (seconds.empty()?std::string{}:seconds+" s")+(seconds.empty() || fps.empty()?std::string{}:" · ")+
        (fps.empty()?std::string{}:fps+" fps"));
    if(playback) {
        media=review::ReviewMediaModel::create(review::defaultReviewMediaStrings());
        if(auto attached=media->setPlayback(std::move(playback));!attached)throw std::runtime_error(attached.error().message);
        if(auto visible=media->setVisible(true);!visible)throw std::runtime_error(visible.error().message);
        mediaView=ii::gui::compiled_view_source([media=media](ii::gui::WidgetBuilder &widgets) {
            return review::buildReviewMedia(widgets,{},media);
        });
    }
}
std::shared_ptr<RemakeVideoReviewModel> RemakeVideoReviewModel::create(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<generation::Queue> queue,generation::Queue::Job job,std::shared_ptr<CanvasFileModel> files,
    Apply apply,std::function<void()> close,bool importAvailable,std::shared_ptr<review::ReviewPlaybackPort> playback) {
    auto model=std::shared_ptr<RemakeVideoReviewModel>(new RemakeVideoReviewModel(std::move(document),std::move(queue),
        std::move(job),std::move(files),std::move(apply),std::move(close),importAvailable,std::move(playback)));
    model->start();return model;
}
void RemakeVideoReviewModel::start() {
    const std::weak_ptr<RemakeVideoReviewModel> weak=shared_from_this();
    outputsObserver_=queue_->outputs.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    jobObserver_=job_->state.observe([weak](auto,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    boardsObserver_=document_->artboards.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    generationObserver_=document_->documentGeneration.observe([weak](auto,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    titleObserver_=document_->title.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    busyObserver_=files_->busy.observe([weak](bool busy,std::uint64_t){
        if(auto self=weak.lock()) {
            if(!busy && self->pending_) {
                self->pending_=false;
                self->actionStatus_=self->files_->error.get().empty()?self->files_->status.get():self->files_->error.get();
                if(!self->files_->error.get().empty() && self->media && self->media->active())(void)self->media->setVisible(true);
            }
            self->refresh();
        }
    });
    refresh();
}
void RemakeVideoReviewModel::refresh() {
    const auto &targetId=*job_->request.artboardTarget;
    const bool sameDocument=document_->documentGeneration.get()==targetId.documentGeneration;
    const auto &boards=document_->artboards.get();
    const auto board=std::ranges::find_if(boards,[&](const auto &row){return row.token==targetId.artboardId;});
    const bool validTarget=sameDocument && board!=boards.end();
    (void)title.set(sameDocument?document_->title.get():"Document unavailable");
    (void)target.set(validTarget?board->name:"Unavailable");
    std::string previousPath;
    const auto previous=resultIndex.get();
    if(previous>=0 && static_cast<std::size_t>(previous)<entries_.size())previousPath=vm::text(vm::get(entries_[previous],"path"));
    std::vector<vm::Value> entries;std::vector<std::string> names;
    for(const auto &output:queue_->outputs.get()) {
        if(output.jobId!=job_->id)continue;
        const auto path=vm::text(vm::get(output.entry,"path"));
        if(path.empty())continue;
        auto value=vm::object(output.entry);value["jobId"]=vm::Value(job_->id);entries.emplace_back(std::move(value));
        const auto end=path.find_last_of("/\\");
        names.push_back(std::to_string(names.size()+1)+" · "+(end==std::string::npos?path:path.substr(end+1)));
    }
    int selected=0;
    if(!previousPath.empty())for(std::size_t i=0;i<entries.size();++i)
        if(vm::text(vm::get(entries[i],"path"))==previousPath){selected=static_cast<int>(i);break;}
    entries_=std::move(entries);
    (void)resultIndex.set(selected);(void)resultNames.set(std::move(names));
    (void)multiple.set(entries_.size()>1);
    (void)result.set(std::to_string(entries_.size())+(entries_.size()==1?" video":" videos"));
    if(media && media->active()) {
        const auto path=entries_.empty()?std::string{}:vm::text(vm::get(entries_[selected],"path"));
        if(auto projected=media->setResult(true,{},path);!projected)actionStatus_=projected.error().message;
    }
    const auto state=job_->state.get();
    (void)canApply.set(importAvailable_ && validTarget && state==generation::QueueState::Completed && !entries_.empty() && !files_->busy.get() && !pending_);
    std::string message;
    if(!validTarget)message="The generation target is no longer available.";
    else if(!importAvailable_)message="Video import is unavailable in this build.";
    else if(pending_)message="Adding video to the timeline…";
    else if(!actionStatus_.empty())message=actionStatus_;
    else if(state==generation::QueueState::Failed)message=job_->error.get().empty()?"Generation failed.":job_->error.get();
    else if(state==generation::QueueState::Canceled)message="Generation canceled.";
    else if(state!=generation::QueueState::Completed)message="Waiting for the generated video.";
    else if(entries_.empty())message="No video result is available.";
    (void)status.set(std::move(message));
}
ii::core::Result<void> RemakeVideoReviewModel::selectResult(int index) {
    if(index<0 || static_cast<std::size_t>(index)>=entries_.size())
        return ii::core::fail(ii::core::ErrorCode::out_of_range,"Video result selection is invalid");
    (void)resultIndex.set(index);refresh();return {};
}
ii::core::Result<void> RemakeVideoReviewModel::apply() {
    if(!canApply.get())return ii::core::fail(ii::core::ErrorCode::unsupported,"Video result cannot be applied");
    const auto keepAlive=shared_from_this();
    const auto index=resultIndex.get();
    if(index<0 || static_cast<std::size_t>(index)>=entries_.size())
        return ii::core::fail(ii::core::ErrorCode::out_of_range,"Video result selection is invalid");
    const auto entry=entries_[index];pending_=true;actionStatus_.clear();refresh();
    if(media && media->active())(void)media->setVisible(false);
    auto result=apply_(entry);
    if(!result){pending_=false;actionStatus_=result.error().message;if(media && media->active())(void)media->setVisible(true);refresh();return result;}
    return {};
}
void RemakeVideoReviewModel::discard(){const auto keepAlive=shared_from_this();if(media && media->active())(void)media->setVisible(false);if(close_)close_();}
void RemakeVideoReviewModel::sizeChanged(double w,double h){
    if(std::isfinite(w) && std::isfinite(h) && w>=0 && h>=0){(void)width.set(w);(void)height.set(h);}
}
ii::core::Result<void> buildRemakeVideoReview(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
    std::shared_ptr<RemakeVideoReviewModel> model) {
    if(!model)return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Video review requires a model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeVideoReviewBackend>([model]{return NativeRemakeVideoReviewBackend(model);});
    return lvui_generated::NativeRemakeVideoReview::build(builder,parent,[](auto &){},nullptr,factories);
}
}
