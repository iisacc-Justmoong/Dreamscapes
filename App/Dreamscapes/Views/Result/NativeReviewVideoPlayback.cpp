#include "NativeReviewVideoPlayback.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include <iiFileProviderNative.h>
#if DREAMSCAPES_VIDEO_IMPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <expected>
#include <limits>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

namespace dreamscapes::review {
using ii::core::ErrorCode;
namespace {
// A delivered image owns its pixels; no decoder, file handle or temporary
// frame is borrowed by the event loop after the worker completes.
struct PreviewFrame final {
    std::shared_ptr<const ii::gui::RasterImage> image;
    std::int64_t pts=0,duration=0;
    std::optional<std::int64_t> next;
    bool last=false;
};

#if DREAMSCAPES_VIDEO_IMPORT
namespace video=ii::visual::video;
namespace image=ii::visual::image;
std::unexpected<ii::core::Error> codecFailure(const image::Error &error) {
    const auto code=error.code==image::ErrorCode::limit_exceeded?ErrorCode::out_of_range:
        error.code==image::ErrorCode::unsupported_format?ErrorCode::unsupported:
        error.code==image::ErrorCode::cancelled?ErrorCode::cancelled:ErrorCode::failed;
    return ii::core::fail(code,error.message.empty()?"Cannot decode video preview":error.message);
}
// The provider owns a read handle only during this worker call. A file that
// changed since load, during decoding, or while its handle was acquired fails
// explicitly; it cannot replace the selected source behind a running preview.
template<class T,class Operation>
ii::core::Result<T> withVideoInput(const std::filesystem::path &path,
    const std::optional<iiFileProvider::ObjectSourceIdentity> &expected,std::stop_token stop,Operation operation) {
    try {
        if(stop.stop_requested())return ii::core::fail(ErrorCode::cancelled,"Video preview was canceled");
        const auto identity=iiFileProvider::ObjectSource::inspect(path);
        if(expected && identity!=*expected)return ii::core::fail(ErrorCode::busy,"Video changed during preview");
        auto file=iiFileProvider::native::File::openRead(path);
        if(!file || file->size()!=identity.size)return ii::core::fail(ErrorCode::busy,"Video changed while opening");
        video::StreamInput source{identity.size,[&](std::uint64_t offset,std::span<std::uint8_t> destination)->image::Result<std::size_t>{
            if(stop.stop_requested())return std::unexpected(image::Error{image::ErrorCode::cancelled,"Video preview was canceled"});
            if(!file->seek(offset))return std::unexpected(image::Error{image::ErrorCode::codec_failure,"Cannot seek video input"});
            const auto count=file->read(reinterpret_cast<char*>(destination.data()),static_cast<std::int64_t>(destination.size()));
            if(count<=0)return std::unexpected(image::Error{image::ErrorCode::codec_failure,"Cannot read video input"});
            return static_cast<std::size_t>(count);
        }};
        auto result=operation(source,identity);
        if(!result)return result;
        if(iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Video changed during preview");
        return result;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot read video preview",std::current_exception());}
}
ii::core::Result<PreviewFrame> makePreview(video::Frame frame,std::optional<std::int64_t> next,bool last) {
    auto raster=ii::gui::rgba_image(frame.image.width,frame.image.height,std::move(frame.image.rgba));
    if(!raster)return std::unexpected(raster.error());
    return PreviewFrame{std::move(*raster),frame.pts,frame.duration,next,last};
}
#endif
}

// Immutable metadata and the first frame survive pause/replay. Later frames
// are requested separately, so retained pixels do not grow with duration.
struct NativeReviewVideoPlayback::Decoded final {
    struct Audio final {
        std::uint32_t index=0,rate=0,channels=0;
        int numerator=0,denominator=0;
        std::int64_t firstPts=0;
    };
    std::filesystem::path path;
    iiFileProvider::ObjectSourceIdentity identity;
    std::shared_ptr<const ii::gui::RasterImage> firstImage;
    std::int64_t firstPts=0,firstDuration=0,durationMs=0;
    std::optional<std::int64_t> firstNext;
    bool firstIsLast=false;
    std::uint32_t numerator=0,denominator=0;
    int timeNumerator=0,timeDenominator=0;
    std::vector<Audio> audio;
};
struct NativeReviewVideoPlayback::Bridge final {
    using Value=std::variant<ii::core::Result<Decoded>,ii::core::Result<PreviewFrame>>;
    struct Completion final {std::uint64_t serial,request;Value value;};
    std::mutex mutex;
    std::optional<Completion> completion;
    struct AudioFailure final {std::uint64_t serial,request;std::string message;};
    std::optional<AudioFailure> audioFailure;
    ii::runtime::EventLoop::Sender sender;
    ii::runtime::TaskToken wake;
    std::uint64_t serial=0,request=0,audioRequest=0;
    bool closed=false;
};
NativeReviewVideoPlayback::NativeReviewVideoPlayback(ii::runtime::EventLoop::Sender sender,Submit submit,Now now,ReviewAudioRunner audio)
    :sender_(std::move(sender)),submit_(std::move(submit)),now_(std::move(now)),audioRunner_(std::move(audio)) {
    if(!submit_ || !now_)throw std::invalid_argument("Review playback requires a worker and clock");
#if DREAMSCAPES_VIDEO_IMPORT
    if (!audioRunner_) audioRunner_=[](const auto &request,std::stop_token stop) {
        return playReviewAudio(request,stop,[]{return makeReviewAudioOutput();},
            [](auto duration){std::this_thread::sleep_for(duration);});
    };
#endif
}
std::shared_ptr<NativeReviewVideoPlayback> NativeReviewVideoPlayback::create(ii::runtime::EventLoop &loop,Submit submit,Now now,ReviewAudioRunner audio) {
    return create(loop.sender(),std::move(submit),std::move(now),std::move(audio));
}
std::shared_ptr<NativeReviewVideoPlayback> NativeReviewVideoPlayback::create(ii::runtime::EventLoop::Sender sender,Submit submit,Now now,ReviewAudioRunner audio) {
    auto result=std::shared_ptr<NativeReviewVideoPlayback>(new NativeReviewVideoPlayback(std::move(sender),std::move(submit),std::move(now),std::move(audio)));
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
    {std::lock_guard lock(bridge_->mutex);bridge_->serial=serial;bridge_->request=0;bridge_->audioRequest=0;
        bridge_->completion.reset();bridge_->audioFailure.reset();}
    auto bridge=bridge_;bool accepted=false;
    try {
        accepted=submit_([bridge,path=*path,serial,stop=decodeStop_.get_token()] {
            ii::core::Result<Decoded> result=ii::core::fail(ErrorCode::unsupported,"Video preview is unavailable in this build");
#if DREAMSCAPES_VIDEO_IMPORT
            result=withVideoInput<Decoded>(path,std::nullopt,stop,[&](const video::StreamInput &source,const auto &identity)->ii::core::Result<Decoded>{
                auto info=video::inspect_stream(source,{},[stop]{return stop.stop_requested();});
                if(!info)return codecFailure(info.error());
                const auto &streams=info->streams;const auto &display=info->display;
                const std::array<std::int32_t,9> matrix{65536,0,0,0,65536,0,0,0,1073741824};
                const auto ratio=display.sample_aspect_ratio;
                if(streams.video!=1 || info->audio_indices.size()!=streams.audio || streams.subtitle || streams.attachment || streams.data || streams.other ||
                   (ratio.numerator && ratio.numerator!=ratio.denominator) ||
                   (display.has_display_matrix && display.display_matrix!=matrix) ||
                   (!display.rotation_tag.empty() && display.rotation_tag!="0") ||
                   display.video.spatial.projection!=ii::visual::spatial::Projection::rectilinear ||
                   display.video.spatial.stereo!=ii::visual::spatial::StereoLayout::mono ||
                   display.video.spatial.pose.translation!=std::array<double,3>{0,0,0} ||
                   display.video.spatial.pose.rotation!=std::array<double,4>{0,0,0,1})
                    return ii::core::fail(ErrorCode::unsupported,"Video display metadata cannot be presented by this preview");
                const auto rate=display.video.frame_rate,base=display.video.time_base;
                if(rate.numerator<=0 || rate.denominator<=0 || base.numerator<=0 || base.denominator<=0)
                    return ii::core::fail(ErrorCode::unsupported,"Video preview timing is unavailable");
                std::optional<video::Frame> first;std::optional<std::int64_t> firstNext;
                auto scan=video::decode_stream(source,[&](std::uint64_t index,const video::Frame &frame)->image::Result<bool>{
                    if(index==0){first=frame;return true;}firstNext=frame.pts;return false;},
                                                {},[stop]{return stop.stop_requested();});
                if(!scan)return codecFailure(scan.error());
                if(!first || scan->frame_display_matrix_differs)
                    return ii::core::fail(ErrorCode::unsupported,"Video frame display metadata cannot be presented");
                std::vector<Decoded::Audio> audio;
                for (const auto index:info->audio_indices) {
                    std::optional<video::AudioStreamInfo> format;std::int64_t firstAudio=0;
                    auto probe=video::decode_audio_stream(source,index,
                        [&](const video::AudioStreamInfo &value,const video::AudioChunk &chunk)->image::Result<bool> {
                            format=value;firstAudio=chunk.pts;return false;
                        },std::nullopt,512ULL*1024*1024,[stop]{return stop.stop_requested();});
                    if (!probe) return codecFailure(probe.error());
                    if (!format || !format->sample_rate || !format->channels || format->channels>2 ||
                        format->time_base.numerator<=0 || format->time_base.denominator<=0)
                        return ii::core::fail(ErrorCode::unsupported,"Video audio cannot be presented by this preview");
                    audio.push_back({index,format->sample_rate,format->channels,format->time_base.numerator,
                                     format->time_base.denominator,firstAudio});
                }
                const auto pts=first->pts;auto frameDuration=first->duration;
                if(scan->complete && frameDuration<=0){
                    const auto ticks=static_cast<long double>(rate.denominator)*base.denominator/
                        (static_cast<long double>(rate.numerator)*base.numerator);
                    if(!std::isfinite(ticks) || ticks<1 || ticks>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
                        return ii::core::fail(ErrorCode::unsupported,"The final video frame duration is unavailable");
                    frameDuration=static_cast<std::int64_t>(std::llround(ticks));
                }
                auto raster=ii::gui::rgba_image(first->image.width,first->image.height,std::move(first->image.rgba));
                if(!raster)return std::unexpected(raster.error());
                const auto milliseconds=std::max(0.0L,static_cast<long double>(display.video.duration)*base.numerator*1000/base.denominator);
                const auto duration=milliseconds>=static_cast<long double>(std::numeric_limits<std::int64_t>::max())?std::numeric_limits<std::int64_t>::max():
                    static_cast<std::int64_t>(std::llround(milliseconds));
                return Decoded{path,identity,std::move(*raster),pts,frameDuration,duration,firstNext,scan->complete,
                    static_cast<std::uint32_t>(rate.numerator),static_cast<std::uint32_t>(rate.denominator),
                    base.numerator,base.denominator,std::move(audio)};
            });
#endif
            {std::lock_guard lock(bridge->mutex);if(bridge->closed || bridge->serial!=serial)return;
                bridge->completion.emplace(Bridge::Completion{serial,0,Bridge::Value{std::in_place_index<0>,std::move(result)}});}
            (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
        });
    } catch (...) {accepted=false;}
    if(!accepted){loading_=false;wantsPlay_=false;return ii::core::fail(ErrorCode::busy,"Video preview worker is unavailable");}
    return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::requestFrame(std::int64_t pts) {
    if(!decoded_ || framePending_)return {};
    if(frameRequest_==std::numeric_limits<std::uint64_t>::max())return ii::core::fail(ErrorCode::out_of_range,"Video preview request identity exhausted");
    const auto request=++frameRequest_,serial=serial_;frameStop_=std::stop_source{};framePending_=true;
    {std::lock_guard lock(bridge_->mutex);bridge_->request=request;bridge_->completion.reset();}
    auto bridge=bridge_;auto decoded=decoded_;bool accepted=false;
    try {
        accepted=submit_([bridge,decoded,serial,request,pts,stop=frameStop_.get_token()] {
            ii::core::Result<PreviewFrame> result=ii::core::fail(ErrorCode::unsupported,"Video preview is unavailable in this build");
#if DREAMSCAPES_VIDEO_IMPORT
            result=withVideoInput<PreviewFrame>(decoded->path,decoded->identity,stop,
                [&](const video::StreamInput &source,const auto &)->ii::core::Result<PreviewFrame>{
                    auto frame=video::decode_frame_covering_pts(source,pts,{},[stop]{return stop.stop_requested();});
                    if(!frame)return codecFailure(frame.error());
                    if(frame->frame_display_matrix_differs)
                        return ii::core::fail(ErrorCode::unsupported,"Video frame display metadata cannot be presented");
                    return makePreview(std::move(frame->frame),frame->next_pts,frame->end_of_stream);
                });
#endif
            {std::lock_guard lock(bridge->mutex);if(bridge->closed || bridge->serial!=serial || bridge->request!=request)return;
                bridge->completion.emplace(Bridge::Completion{serial,request,Bridge::Value{std::in_place_index<1>,std::move(result)}});}
            (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
        });
    } catch (...) {accepted=false;}
    if(!accepted){framePending_=false;return ii::core::fail(ErrorCode::busy,"Video preview worker is unavailable");}
    return {};
}
void NativeReviewVideoPlayback::deliver() {
    if(!active_)return;
    std::optional<Bridge::Completion> completed;
    std::optional<Bridge::AudioFailure> audioFailure;
    {std::lock_guard lock(bridge_->mutex);completed=std::move(bridge_->completion);bridge_->completion.reset();
        audioFailure=std::move(bridge_->audioFailure);bridge_->audioFailure.reset();}
    if (audioFailure && audioFailure->serial==serial_ && audioFailure->request==audioRequest_) {
        const auto serial=serial_;
        audioStop_.request_stop();if (playing_) {(void)sender_.cancel(timer_);playing_=false;}
        wantsPlay_=false;emitState(ReviewPlaybackState::paused,position_);
        if (active_ && serial_==serial) if (auto callback=events_.error) callback(generation_,std::move(audioFailure->message));
        return;
    }
    if(!completed || completed->serial!=serial_)return;
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    auto failed=[&](const auto &error) {
        wantsPlay_=false;if(playing_){(void)sender_.cancel(timer_);playing_=false;}
        emitState(ReviewPlaybackState::paused,position_);
        if(active_ && serial_==serial && error.code!=ErrorCode::cancelled)if(auto callback=events_.error)callback(generation_,error.message);
    };
    if(completed->request==0){
        loading_=false;auto &result=std::get<0>(completed->value);
        if(!result){failed(result.error());return;}
        try {decoded_=std::make_shared<const Decoded>(std::move(*result));}
        catch (...) {wantsPlay_=false;emitState(ReviewPlaybackState::paused,0);
            if(active_ && serial_==serial)if(auto callback=events_.error)callback(generation_,"Cannot retain video preview");return;}
        currentPts_=decoded_->firstPts;currentDuration_=decoded_->firstDuration;duration_=decoded_->durationMs;
        nextPts_=decoded_->firstNext;currentIsLast_=decoded_->firstIsLast;position_=0;ended_=false;
        if(currentIsLast_ && currentDuration_>0 && currentPts_<=std::numeric_limits<std::int64_t>::max()-currentDuration_)
            duration_=timeForPts(currentPts_+currentDuration_);
        emitState(ReviewPlaybackState::paused,0);if(!active_ || serial_!=serial)return;
        emitFrame(decoded_->firstImage);if(!active_ || serial_!=serial)return;
        if(wantsPlay_){wantsPlay_=false;if(auto started=beginPlayback();!started){auto callback=events_.error;if(callback)callback(generation_,started.error().message);}}
        return;
    }
    if(completed->request!=frameRequest_)return;
    framePending_=false;auto &result=std::get<1>(completed->value);
    if(!result){failed(result.error());return;}
    currentPts_=result->pts;currentDuration_=result->duration;nextPts_=result->next;currentIsLast_=result->last;
    if(currentIsLast_ && currentDuration_<=0){
        const auto ticks=static_cast<long double>(decoded_->denominator)*decoded_->timeDenominator/
            (static_cast<long double>(decoded_->numerator)*decoded_->timeNumerator);
        if(!std::isfinite(ticks) || ticks<1 || ticks>=static_cast<long double>(std::numeric_limits<std::int64_t>::max())){
            failed(ii::core::Error{ErrorCode::unsupported,"The final video frame duration is unavailable"});return;}
        currentDuration_=static_cast<std::int64_t>(std::llround(ticks));
    }
    if(currentIsLast_ && currentDuration_>0 && currentPts_<=std::numeric_limits<std::int64_t>::max()-currentDuration_)
        duration_=timeForPts(currentPts_+currentDuration_);
    emitFrame(std::move(result->image));if(!active_ || serial_!=serial)return;
    if(playing_){if(auto advanced=advance();!advanced)failed(advanced.error());}
    else emitState(ReviewPlaybackState::paused,position_);
}
std::int64_t NativeReviewVideoPlayback::timeForPts(std::int64_t pts) const {
    if(!decoded_ || pts<=decoded_->firstPts)return 0;
    const auto value=(static_cast<long double>(pts)-decoded_->firstPts)*decoded_->timeNumerator*1000/decoded_->timeDenominator;
    return value>=static_cast<long double>(std::numeric_limits<std::int64_t>::max())?std::numeric_limits<std::int64_t>::max():static_cast<std::int64_t>(std::llround(value));
}
void NativeReviewVideoPlayback::emitState(ReviewPlaybackState state,std::int64_t position) {
    auto callback=events_.state;if(callback)callback(generation_,state,position,duration_);
}
void NativeReviewVideoPlayback::emitFrame(std::shared_ptr<const ii::gui::RasterImage> image) {
    auto callback=events_.frame;if(callback && image)callback(generation_,std::move(image));
}
ii::core::Result<void> NativeReviewVideoPlayback::beginAudio() {
    if (!decoded_ || decoded_->audio.empty()) return {};
    if (!audioRunner_) return ii::core::fail(ErrorCode::unsupported,"Video audio playback is unavailable");
    if (audioRequest_==std::numeric_limits<std::uint64_t>::max())
        return ii::core::fail(ErrorCode::out_of_range,"Video audio request identity exhausted");
    const auto request=++audioRequest_,serial=serial_;audioStop_=std::stop_source{};
    {std::lock_guard lock(bridge_->mutex);bridge_->audioRequest=request;bridge_->audioFailure.reset();}
    auto decoded=decoded_;auto bridge=bridge_;auto runner=audioRunner_;auto now=now_;
    const auto position=position_;const auto origin=origin_;const auto stop=audioStop_.get_token();
    bool accepted=false;
    try {accepted=submit_([decoded,bridge,runner,now,position,origin,stop,serial,request] {
        // A track may run for the whole video. Submitting every track to the
        // shared bounded worker pool can occupy all workers and prevent the
        // next video frame from decoding. One group owns the per-track threads
        // and joins them before it returns; no thread or source is detached.
        std::stop_source groupStop;
        std::stop_callback cancelGroup(stop,[&]{groupStop.request_stop();});
        auto report=[&](std::string message) {
            bool deliver=false;
            {std::lock_guard lock(bridge->mutex);
                if (!stop.stop_requested() && !bridge->closed && bridge->serial==serial &&
                    bridge->audioRequest==request && !bridge->audioFailure) {
                    bridge->audioFailure=Bridge::AudioFailure{serial,request,std::move(message)};deliver=true;
                }}
            groupStop.request_stop();
            if (deliver) (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
        };
        std::vector<std::jthread> threads;
        try {
            threads.reserve(decoded->audio.size());
            for (const auto &track:decoded->audio) {
                if (groupStop.stop_requested()) break;
                threads.emplace_back([&,track] {
                    const auto trackStop=groupStop.get_token();
                    ii::core::Result<void> result=ii::core::fail(ErrorCode::unsupported,"Video audio is unavailable in this build");
#if DREAMSCAPES_VIDEO_IMPORT
                    result=withVideoInput<void>(decoded->path,decoded->identity,trackStop,
                        [&](const video::StreamInput &source,const auto &)->ii::core::Result<void> {
                            ReviewAudioRequest input{source.length,[&](std::uint64_t offset,std::span<std::uint8_t> bytes)->ii::core::Result<std::size_t> {
                                auto read=source.read_at(offset,bytes);
                                if (!read) return ii::core::fail(ErrorCode::failed,read.error().message);
                                return *read;
                            },track.index,track.rate,track.channels,track.numerator,track.denominator,
                              decoded->timeNumerator,decoded->timeDenominator,track.firstPts,decoded->firstPts,position,origin,now};
                            return runner(input,trackStop);
                        });
#endif
                    if (!result && !trackStop.stop_requested()) report(result.error().message);
                });
            }
        } catch (...) {report("Cannot start video audio workers");}
    });} catch (...) {accepted=false;}
    if (!accepted) {audioStop_.request_stop();return ii::core::fail(ErrorCode::busy,"Video audio worker is unavailable");}
    return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::beginPlayback() {
    if(!decoded_)return ii::core::fail(ErrorCode::unsupported,"No decoded video is available");
    if(playing_)return {};
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    if(ended_){position_=0;currentPts_=decoded_->firstPts;currentDuration_=decoded_->firstDuration;
        nextPts_=decoded_->firstNext;currentIsLast_=decoded_->firstIsLast;ended_=false;emitFrame(decoded_->firstImage);
        if(!active_ || serial_!=serial)return ii::core::fail(ErrorCode::cancelled,"Video preview changed");}
    firstPosition_=position_;origin_=now_();
    const auto period=std::max(std::chrono::ceil<ii::runtime::Clock::duration>(
        std::chrono::duration<long double>(static_cast<long double>(decoded_->denominator)/decoded_->numerator)),
        std::chrono::duration_cast<ii::runtime::Clock::duration>(std::chrono::milliseconds(8)));
    const std::weak_ptr<NativeReviewVideoPlayback> weak=shared_from_this();
    auto timer=sender_.every(period,[weak]{if(auto self=weak.lock())(void)self->advance();});
    if(!timer)return ii::core::fail(ErrorCode::busy,"Video preview timer is unavailable");
    timer_=timer.token;playing_=true;
    if (auto started=beginAudio();!started) {(void)sender_.cancel(timer_);playing_=false;return started;}
    emitState(ReviewPlaybackState::playing,position_);return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::play() {
    if(auto valid=writable();!valid)return valid;
    if(source_.empty())return ii::core::fail(ErrorCode::unsupported,"No video is selected");
    if(decoded_)return beginPlayback();
    wantsPlay_=true;auto result=loading_?ii::core::Result<void>{}:beginDecode();
    if(result)emitState(ReviewPlaybackState::playing,0);return result;
}
ii::core::Result<void> NativeReviewVideoPlayback::pause() {
    if(auto valid=writable();!valid)return valid;
    wantsPlay_=false;audioStop_.request_stop();
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->audioRequest=0;bridge_->audioFailure.reset();}
    if(!playing_){if(loading_)emitState(ReviewPlaybackState::paused,0);return {};}
    if(auto result=advance();!result)return result;
    if(playing_){(void)sender_.cancel(timer_);playing_=false;emitState(ReviewPlaybackState::paused,position_);}
    return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::replay() {
    if(auto valid=writable();!valid)return valid;
    if(source_.empty())return ii::core::fail(ErrorCode::unsupported,"No video is selected");
    if(!decoded_){wantsPlay_=true;auto result=loading_?ii::core::Result<void>{}:beginDecode();
        if(result)emitState(ReviewPlaybackState::playing,0);return result;}
    if(playing_){(void)sender_.cancel(timer_);playing_=false;}
    audioStop_.request_stop();
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->audioRequest=0;bridge_->audioFailure.reset();}
    frameStop_.request_stop();framePending_=false;
    if(frameRequest_==std::numeric_limits<std::uint64_t>::max())return ii::core::fail(ErrorCode::out_of_range,"Video preview request identity exhausted");
    ++frameRequest_;{std::lock_guard lock(bridge_->mutex);bridge_->request=frameRequest_;bridge_->completion.reset();}
    position_=0;currentPts_=decoded_->firstPts;currentDuration_=decoded_->firstDuration;
    nextPts_=decoded_->firstNext;currentIsLast_=decoded_->firstIsLast;ended_=false;
    const auto keepAlive=shared_from_this();const auto serial=serial_;
    emitFrame(decoded_->firstImage);
    if(!active_ || serial_!=serial)return ii::core::fail(ErrorCode::cancelled,"Video preview changed");
    return beginPlayback();
}
ii::core::Result<void> NativeReviewVideoPlayback::advance() {
    if(auto valid=writable();!valid)return valid;
    if(!playing_ || !decoded_)return {};
    const auto elapsed=std::max(0.0L,std::chrono::duration<long double,std::milli>(now_()-origin_).count());
    const auto milliseconds=static_cast<long double>(firstPosition_)+elapsed;
    if(milliseconds>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))return ii::core::fail(ErrorCode::out_of_range,"Video preview time is unrepresentable");
    position_=static_cast<std::int64_t>(milliseconds);
    const auto ticks=std::floor(milliseconds*decoded_->timeDenominator/(1000*static_cast<long double>(decoded_->timeNumerator)));
    if(ticks>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()) ||
       ticks>static_cast<long double>(std::numeric_limits<std::int64_t>::max())-decoded_->firstPts)
        return ii::core::fail(ErrorCode::out_of_range,"Video timestamp is unrepresentable");
    const auto target=decoded_->firstPts+static_cast<std::int64_t>(ticks);
    if(currentIsLast_ && currentDuration_>0 && currentPts_<=std::numeric_limits<std::int64_t>::max()-currentDuration_ &&
       target>=currentPts_+currentDuration_){
        (void)sender_.cancel(timer_);audioStop_.request_stop();playing_=false;ended_=true;position_=timeForPts(currentPts_+currentDuration_);
        emitState(ReviewPlaybackState::paused,position_);return {};
    }
    if(target<currentPts_ || (!currentIsLast_ && (!nextPts_ || target>=*nextPts_)))
        if(auto requested=requestFrame(target);!requested)return requested;
    emitState(ReviewPlaybackState::playing,position_);return {};
}
ii::core::Result<void> NativeReviewVideoPlayback::stop() {
    if(auto valid=writable();!valid)return valid;
    if(serial_==std::numeric_limits<std::uint64_t>::max())return ii::core::fail(ErrorCode::out_of_range,"Video preview identity exhausted");
    ++serial_;decodeStop_.request_stop();frameStop_.request_stop();audioStop_.request_stop();if(playing_)(void)sender_.cancel(timer_);
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->serial=serial_;bridge_->audioRequest=0;
        bridge_->completion.reset();bridge_->audioFailure.reset();}
    source_.clear();decoded_.reset();loading_=false;wantsPlay_=false;playing_=false;ended_=false;framePending_=false;
    position_=0;duration_=0;currentIsLast_=false;nextPts_.reset();return {};
}
void NativeReviewVideoPlayback::close() {
    if(owner_!=std::this_thread::get_id())throw std::logic_error("Video preview requires its owner thread");
    if(!active_)return;(void)stop();active_=false;events_={};submit_={};now_={};audioRunner_={};
    if(bridge_){std::lock_guard lock(bridge_->mutex);bridge_->closed=true;bridge_->completion.reset();}
    (void)sender_.cancel(signal_);
}
} // namespace dreamscapes::review
