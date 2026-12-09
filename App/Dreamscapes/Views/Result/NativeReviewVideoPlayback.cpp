#include "NativeReviewVideoPlayback.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace dreamscapes::review {
using ii::core::ErrorCode;
struct NativeReviewVideoPlayback::Decoded final {
    std::vector<std::shared_ptr<const ii::gui::RasterImage>> frames;
    std::uint32_t numerator=0,denominator=0;
};
struct NativeReviewVideoPlayback::Bridge final {
    struct Completion final {std::uint64_t serial;ii::core::Result<Decoded> result;};
    std::mutex mutex;
    std::optional<Completion> completion;
    ii::runtime::EventLoop::Sender sender;
    ii::runtime::TaskToken wake;
    std::uint64_t serial=0;
    bool closed=false;
};
NativeReviewVideoPlayback::NativeReviewVideoPlayback(ii::runtime::EventLoop::Sender sender,Submit submit,Now now)
    :sender_(std::move(sender)),submit_(std::move(submit)),now_(std::move(now)) {
    if(!submit_ || !now_)throw std::invalid_argument("Review playback requires a worker and clock");
}
std::shared_ptr<NativeReviewVideoPlayback> NativeReviewVideoPlayback::create(ii::runtime::EventLoop &loop,Submit submit,Now now) {
    return create(loop.sender(),std::move(submit),std::move(now));
}
std::shared_ptr<NativeReviewVideoPlayback> NativeReviewVideoPlayback::create(ii::runtime::EventLoop::Sender sender,Submit submit,Now now) {
    auto result=std::shared_ptr<NativeReviewVideoPlayback>(new NativeReviewVideoPlayback(std::move(sender),std::move(submit),std::move(now)));
    result->start();return result;
}
void NativeReviewVideoPlayback::start() {
    const std::weak_ptr<NativeReviewVideoPlayback> weak=shared_from_this();
    auto signal=sender_.on_signal([weak]{if(auto self=weak.lock())self->deliver();});
    if(!signal)throw std::runtime_error("Cannot register video preview delivery");
    signal_=signal.token;bridge_=std::make_shared<Bridge>();bridge_->sender=sender_;bridge_->wake=signal_;
}
NativeReviewVideoPlayback::~NativeReviewVideoPlayback(){if(active_ && owner_==std::this_thread::get_id())try{close();}catch(...){}}
ii::core::Result<void> NativeReviewVideoPlayback::writable() const {
    if(owner_!=std::this_thread::get_id())return ii::core::fail(ErrorCode::wrong_executor,"Video preview requires its owner thread");
    if(!active_)return ii::core::fail(ErrorCode::closed,"Video preview is closed");
    return {};
}
void NativeReviewVideoPlayback::setEvents(Events events) {
    if(!writable())throw std::logic_error("Video preview is unavailable on this thread");
    events_=std::move(events);
}
ii::core::Result<void> NativeReviewVideoPlayback::load(std::string source,std::uint64_t generation) {
    if(auto valid=writable();!valid)return valid;
    const auto path=ii::core::path_from_utf8(source);
    if(!path || !native::isCanvasVideo(*path))
        return ii::core::fail(ErrorCode::invalid_argument,"Video preview needs an absolute supported file path");
    if(auto stopped=stop();!stopped)return stopped;
    source_=std::move(source);generation_=generation;return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::beginDecode() {
    const auto path=ii::core::path_from_utf8(source_);
    if(!path)return ii::core::fail(ErrorCode::invalid_argument,"Video preview path is invalid");
    if(serial_==std::numeric_limits<std::uint64_t>::max())return ii::core::fail(ErrorCode::out_of_range,"Video preview identity exhausted");
    const auto serial=++serial_;decodeStop_=std::stop_source{};loading_=true;
    {std::lock_guard lock(bridge_->mutex);bridge_->serial=serial;bridge_->completion.reset();}
    auto bridge=bridge_;bool accepted=false;
    try {
        accepted=submit_([bridge,path=*path,serial,stop=decodeStop_.get_token()] {
            ii::core::Result<Decoded> result=ii::core::fail(ErrorCode::failed,"Cannot decode video preview");
            try {
                auto imported=native::importCanvasVideo(path,stop);
                if(!imported)result=std::unexpected(imported.error());
                else {
                    auto *video=imported->document.assets.size()==1?
                        std::get_if<iiSharedCanvas::VideoAsset>(&imported->document.assets.front()):nullptr;
                    if(!video || video->frames.empty() || !video->frameRate.numerator || !video->frameRate.denominator)
                        result=ii::core::fail(ErrorCode::invalid_argument,"Decoded video preview is invalid");
                    else {
                        Decoded decoded;decoded.numerator=video->frameRate.numerator;decoded.denominator=video->frameRate.denominator;
                        decoded.frames.reserve(video->frames.size());
                        for(auto &frame:video->frames) {
                            if(stop.stop_requested()){result=ii::core::fail(ErrorCode::cancelled,"Video preview was canceled");break;}
                            std::vector<std::uint8_t> rgba(frame.pixels.size()*4);
                            for(std::size_t i=0;i<frame.pixels.size();++i){const auto pixel=frame.pixels[i];
                                rgba[4*i]=static_cast<std::uint8_t>(pixel>>16);rgba[4*i+1]=static_cast<std::uint8_t>(pixel>>8);
                                rgba[4*i+2]=static_cast<std::uint8_t>(pixel);rgba[4*i+3]=static_cast<std::uint8_t>(pixel>>24);}
                            auto image=ii::gui::rgba_image(static_cast<std::uint32_t>(frame.width),static_cast<std::uint32_t>(frame.height),std::move(rgba));
                            if(!image){result=std::unexpected(image.error());break;}
                            decoded.frames.push_back(std::move(*image));
                            std::vector<std::uint32_t>().swap(frame.pixels);
                        }
                        if(decoded.frames.size()==video->frames.size() && !stop.stop_requested())result=std::move(decoded);
                    }
                }
            } catch (...) {result=ii::core::fail(ErrorCode::failed,"Cannot decode video preview",std::current_exception());}
            {
                std::lock_guard lock(bridge->mutex);
                if(bridge->closed || bridge->serial!=serial)return;
                bridge->completion.emplace(Bridge::Completion{serial,std::move(result)});
            }
            (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
        });
    } catch (...) {accepted=false;}
    if(!accepted){loading_=false;wantsPlay_=false;return ii::core::fail(ErrorCode::busy,"Video preview worker is unavailable");}
    return {};
}
void NativeReviewVideoPlayback::deliver() {
    if(!active_)return;
    std::optional<Bridge::Completion> completed;
    {std::lock_guard lock(bridge_->mutex);completed=std::move(bridge_->completion);bridge_->completion.reset();}
    if(!completed || completed->serial!=serial_)return;
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    loading_=false;
    if(!completed->result){wantsPlay_=false;emitState(ReviewPlaybackState::paused,0);
        if(!active_ || serial_!=serial)return;
        auto callback=events_.error;
        if(callback && completed->result.error().code!=ErrorCode::cancelled)callback(generation_,completed->result.error().message);
        return;}
    try {decoded_=std::make_shared<const Decoded>(std::move(*completed->result));}
    catch (...) {wantsPlay_=false;emitState(ReviewPlaybackState::paused,0);
        if(active_ && serial_==serial)if(auto callback=events_.error)callback(generation_,"Cannot retain decoded video preview");
        return;}
    frame_=0;ended_=false;
    emitState(ReviewPlaybackState::paused,0);
    if(!active_ || serial_!=serial)return;
    emitFrame(0);
    if(!active_ || serial_!=serial)return;
    if(wantsPlay_){wantsPlay_=false;if(auto started=beginPlayback();!started){auto callback=events_.error;if(callback)callback(generation_,started.error().message);}}
}
std::int64_t NativeReviewVideoPlayback::frameTime(std::size_t frame) const {
    if(!decoded_ || !decoded_->numerator)return 0;
    const auto value=static_cast<long double>(frame)*decoded_->denominator*1000/decoded_->numerator;
    return value>=static_cast<long double>(std::numeric_limits<std::int64_t>::max())?
        std::numeric_limits<std::int64_t>::max():static_cast<std::int64_t>(std::llround(value));
}
void NativeReviewVideoPlayback::emitState(ReviewPlaybackState state,std::int64_t position) {
    auto callback=events_.state;if(callback)callback(generation_,state,position,decoded_?frameTime(decoded_->frames.size()):0);
}
void NativeReviewVideoPlayback::emitFrame(std::size_t index) {
    if(!decoded_ || index>=decoded_->frames.size())return;
    auto callback=events_.frame;auto image=decoded_->frames[index];if(callback)callback(generation_,std::move(image));
}
ii::core::Result<void> NativeReviewVideoPlayback::beginPlayback() {
    if(!decoded_ || decoded_->frames.empty())return ii::core::fail(ErrorCode::unsupported,"No decoded video is available");
    if(playing_)return {};
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    if(ended_){frame_=0;ended_=false;emitFrame(frame_);if(!active_ || serial_!=serial)return ii::core::fail(ErrorCode::cancelled,"Video preview changed");}
    first_=frame_;origin_=now_();
    const auto period=std::max(std::chrono::ceil<ii::runtime::Clock::duration>(
        std::chrono::duration<long double>(static_cast<long double>(decoded_->denominator)/decoded_->numerator)),
        std::chrono::duration_cast<ii::runtime::Clock::duration>(std::chrono::milliseconds(8)));
    const std::weak_ptr<NativeReviewVideoPlayback> weak=shared_from_this();
    auto timer=sender_.every(period,[weak]{if(auto self=weak.lock())(void)self->advance();});
    if(!timer)return ii::core::fail(ErrorCode::busy,"Video preview timer is unavailable");
    timer_=timer.token;playing_=true;emitState(ReviewPlaybackState::playing,frameTime(frame_));return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::play() {
    if(auto valid=writable();!valid)return valid;
    if(source_.empty())return ii::core::fail(ErrorCode::unsupported,"No video is selected");
    if(decoded_)return beginPlayback();
    wantsPlay_=true;
    auto result=loading_?ii::core::Result<void>{}:beginDecode();
    if(result)emitState(ReviewPlaybackState::playing,0);
    return result;
}
ii::core::Result<void> NativeReviewVideoPlayback::pause() {
    if(auto valid=writable();!valid)return valid;
    wantsPlay_=false;
    if(!playing_){if(loading_)emitState(ReviewPlaybackState::paused,0);return {};}
    if(auto result=advance();!result)return result;
    if(playing_){(void)sender_.cancel(timer_);playing_=false;emitState(ReviewPlaybackState::paused,frameTime(frame_));}
    return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::replay() {
    if(auto valid=writable();!valid)return valid;
    if(source_.empty())return ii::core::fail(ErrorCode::unsupported,"No video is selected");
    if(!decoded_){wantsPlay_=true;auto result=loading_?ii::core::Result<void>{}:beginDecode();
        if(result)emitState(ReviewPlaybackState::playing,0);return result;}
    if(playing_){(void)sender_.cancel(timer_);playing_=false;}
    frame_=0;ended_=false;emitFrame(0);return beginPlayback();
}
ii::core::Result<void> NativeReviewVideoPlayback::advance() {
    if(auto valid=writable();!valid)return valid;
    if(!playing_ || !decoded_)return {};
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    const auto elapsed=std::max(0.0L,std::chrono::duration<long double>(now_()-origin_).count());
    const auto offset=std::floor(elapsed*decoded_->numerator/decoded_->denominator);
    const auto remaining=decoded_->frames.size()-first_;
    const bool finished=offset>=remaining;
    const auto target=finished?decoded_->frames.size()-1:first_+static_cast<std::size_t>(offset);
    if(target!=frame_){frame_=target;emitFrame(frame_);if(!active_ || serial_!=serial)return {};}
    if(finished){(void)sender_.cancel(timer_);playing_=false;ended_=true;emitState(ReviewPlaybackState::paused,frameTime(decoded_->frames.size()));}
    else emitState(ReviewPlaybackState::playing,frameTime(frame_));
    return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::stop() {
    if(auto valid=writable();!valid)return valid;
    if(serial_==std::numeric_limits<std::uint64_t>::max())return ii::core::fail(ErrorCode::out_of_range,"Video preview identity exhausted");
    ++serial_;decodeStop_.request_stop();if(playing_)(void)sender_.cancel(timer_);
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->serial=serial_;bridge_->completion.reset();}
    source_.clear();decoded_.reset();loading_=false;wantsPlay_=false;playing_=false;ended_=false;frame_=0;
    return {};
}
void NativeReviewVideoPlayback::close() {
    if(owner_!=std::this_thread::get_id())throw std::logic_error("Video preview requires its owner thread");
    if(!active_)return;
    (void)stop();decodeStop_.request_stop();if(playing_)(void)sender_.cancel(timer_);
    active_=false;events_={};submit_={};now_={};
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->closed=true;bridge_->completion.reset();}
    (void)sender_.cancel(signal_);
}
} // namespace dreamscapes::review
