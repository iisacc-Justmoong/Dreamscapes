#include "Dreamscapes/Native/NativeArtboardExport.h"
#include "Dreamscapes/Views/Result/NativeReviewVideoPlayback.h"
#include <iiFileProvider>
#include <iiVisualCodec/VideoCodec.h>
#include <algorithm>
#include <condition_variable>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
void good(ii::core::Result<void> value){if(!value)throw std::runtime_error(value.error().message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}
int main(){
    using namespace dreamscapes;using namespace dreamscapes::native;using namespace dreamscapes::review;using namespace iiSharedCanvas;
    try {
        iiFileProvider::native::TemporaryDirectory temporary(std::filesystem::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(temporary.isValid(),"Cannot create preview fixture");
        Document source;source.extent={64,64};source.timeline={{12,1},2};
        source.artboards={Artboard{"a","A",{{0,0},{64,64}},0xff000000,true}};
        source.assets.emplace_back(RasterAsset{"red",makeRasterLayer(64,64,0xffff0000)});
        source.assets.emplace_back(RasterAsset{"blue",makeRasterLayer(64,64,0xff0000ff)});
        LayerProperties properties{"animation","Animation"};properties.artboardId="a";
        source.layers.emplace_back(DynamicBitmapLayer{properties,KeyframedSource{{0,1}}});
        source.frames={{0,{{"animation","red"}}},{1,{{"animation","blue"}}}};
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;
        const auto files=take(renderArtboardExports(source,0,{"a"},options));
        const auto path=temporary.path()/"preview.mp4";const auto &bytes=files.front().bytes;
        iiFileProvider::native::File::write(path,std::string(reinterpret_cast<const char *>(bytes.data()),bytes.size()));
        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto now=ii::runtime::Clock::now();
        auto player=NativeReviewVideoPlayback::create(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},[&]{return now;});
        std::shared_ptr<const ii::gui::RasterImage> frame;ReviewPlaybackState state=ReviewPlaybackState::stopped;
        std::uint64_t current=0;std::int64_t duration=0;std::string failure;
        player->setEvents({.state=[&](auto generation,auto next,auto,auto total){current=generation;state=next;duration=total;},
            .frame=[&](auto generation,auto value){current=generation;frame=std::move(value);},
            .error=[&](auto,std::string error){failure=std::move(error);}});
        good(player->load(path.string(),7));check(tasks.empty(),"Review eagerly decoded before play");
        good(player->play());check(tasks.size()==1,"Review decode did not use the injected worker");
        auto run=[&] {check(tasks.size()==1,"Expected one preview worker task");
            auto task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();};
        run();
        if (!(current==7 && state==ReviewPlaybackState::playing && frame && frame->rgba()[0]>150 && duration>=166))
            std::cerr << "generation=" << current << " state=" << static_cast<int>(state)
                      << " frame=" << bool(frame) << " duration=" << duration << " error=" << failure << '\n';
        check(current==7 && state==ReviewPlaybackState::playing && frame && frame->rgba()[0]>150 && duration>=166,
              "Review did not present the first video frame and timing");
        now+=std::chrono::milliseconds(90);good(player->advance());
        check(tasks.size()==1,"Playback did not request the next frame asynchronously");run();
        check(frame && frame->rgba()[2]>150,"Playback did not advance to the second frame");
        good(player->pause());check(state==ReviewPlaybackState::paused,"Pause did not preserve the current frame");
        good(player->replay());check(state==ReviewPlaybackState::playing && frame->rgba()[0]>150,"Replay did not restart");
        good(player->stop());check(!player->play(),"Stopped video remained playable");
        good(player->load(path.string(),8));good(player->play());
        check(tasks.size()==1,"Replacement preview was not queued");
        const auto priorFrame=frame;
        good(player->stop());auto task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();
        check(current==8 && frame==priorFrame && failure.empty(),"A stopped preview delivered a stale frame or error");
        check(!player->load("relative.mp4",9),"A relative media path was accepted");

        // A generated sequence beyond the former 4096-frame cap must load
        // and seek near its end without materializing the complete video.
        namespace visual=ii::visual;
        std::vector<std::uint8_t> encoded;std::size_t position=0;
        visual::video::StreamOutput sink{
            [&](std::span<const std::uint8_t> bytes)->visual::image::Result<void>{
                if(position+bytes.size()>encoded.size())encoded.resize(position+bytes.size());
                std::copy(bytes.begin(),bytes.end(),encoded.begin()+position);position+=bytes.size();return {};
            },
            [&](std::uint64_t offset)->visual::image::Result<void>{position=static_cast<std::size_t>(offset);return {};}};
        visual::video::EncodeOptions longOptions;longOptions.container=visual::video::Container::mp4;
        longOptions.codec=visual::video::Codec::mpeg4;longOptions.time_base={1,120};
        auto longVideo=visual::video::encode_sequence_stream(16,16,4200,
            [](std::size_t index)->visual::image::Result<visual::image::Image>{
                visual::image::Image image;image.width=16;image.height=16;image.rgba.resize(16*16*4);
                for(std::size_t i=0;i<16*16;++i){image.rgba[4*i]=index<4199?255:0;
                    image.rgba[4*i+2]=index<4199?0:255;image.rgba[4*i+3]=255;}return image;},sink,std::nullopt,longOptions);
        check(bool(longVideo),"Cannot encode long preview fixture");
        const auto longPath=temporary.path()/"long-preview.mp4";
        iiFileProvider::native::File::write(longPath,std::string(reinterpret_cast<const char *>(encoded.data()),encoded.size()));
        failure.clear();good(player->load(longPath.string(),10));good(player->play());run();
        check(current==10 && frame && frame->rgba()[0]>150 && failure.empty(),"Long preview did not start");
        now+=std::chrono::milliseconds(100);good(player->advance());
        check(tasks.size()==1,"Long preview did not request a later frame");
        good(player->replay());const auto restartedFrame=frame;run();
        check(frame==restartedFrame && failure.empty(),"A stale frame replaced the replayed video");
        now+=std::chrono::milliseconds(34993);good(player->advance());run();
        check(frame && frame->rgba()[2]>150 && failure.empty(),"Long preview did not reach its final frame");
        good(player->stop());
        good(player->load(path.string(),11));good(player->play());run();
        now+=std::chrono::milliseconds(90);good(player->advance());
        check(tasks.size()==1,"Changed-source preview did not request a frame");
        iiFileProvider::native::File::write(path,"changed input");run();
        check(!failure.empty() && state==ReviewPlaybackState::paused,"Changed video was accepted as the original source");
        good(player->stop());
        player->close();

        source.audioAssets.push_back({"sound",48000,1,std::vector<std::int16_t>(8000,12000)});
        source.audioTracks.push_back({"track","Audio",false,0,{{"clip","Clip","sound",0,2,0,0,true}}});
        const auto withAudio=take(renderArtboardExports(source,0,{"a"},options));
        const auto audioPath=temporary.path()/"preview-audio.mp4";
        iiFileProvider::native::File::write(audioPath,std::string(reinterpret_cast<const char *>(withAudio[0].bytes.data()),withAudio[0].bytes.size()));
        std::size_t audioCalls=0;bool failAudio=false;std::string audioError;
        ReviewPlaybackState audioState=ReviewPlaybackState::stopped;
        auto audioPlayer=NativeReviewVideoPlayback::create(loop,[&](ii::runtime::Task value){tasks.push_back(std::move(value));return true;},[&]{return now;},
            [&](const ReviewAudioRequest &request,std::stop_token)->ii::core::Result<void>{
                ++audioCalls;check(request.sampleRate==48000 && request.channels==2,"Wrong preview audio format");
                if(failAudio)return ii::core::fail(ii::core::ErrorCode::failed,"test audio device failure");return {};
            });
        audioPlayer->setEvents({.state=[&](auto,auto value,auto,auto){audioState=value;},
            .error=[&](auto,std::string value){audioError=std::move(value);}});
        good(audioPlayer->load(audioPath.string(),12));good(audioPlayer->play());run();
        check(audioState==ReviewPlaybackState::playing && tasks.size()==1,"Preview audio was not scheduled");
        run();check(audioCalls==1 && audioError.empty(),"Preview audio was not delivered");
        good(audioPlayer->pause());failAudio=true;good(audioPlayer->replay());run();
        check(audioState==ReviewPlaybackState::paused && audioError=="test audio device failure",
              "A preview audio failure was presented as successful playback");
        audioPlayer->close();

        // Four concurrent tracks must leave the shared preview executor free
        // to decode a later video frame while the audio outputs are active.
        std::mutex audioMutex;std::condition_variable audioWake;std::size_t activeTracks=0;
        auto multiPlayer=NativeReviewVideoPlayback::create(loop,[&](ii::runtime::Task value){tasks.push_back(std::move(value));return true;},[&]{return now;},
            [&](const ReviewAudioRequest &,std::stop_token stop)->ii::core::Result<void> {
                std::unique_lock lock(audioMutex);++activeTracks;audioWake.notify_all();
                std::stop_callback wake(stop,[&]{audioWake.notify_all();});
                audioWake.wait_for(lock,std::chrono::seconds(5),[&]{return stop.stop_requested();});
                return {};
            });
        std::shared_ptr<const ii::gui::RasterImage> multiFrame;std::string multiError;
        multiPlayer->setEvents({.frame=[&](auto,auto value){multiFrame=std::move(value);},
            .error=[&](auto,std::string value){multiError=std::move(value);}});
        const auto multiPath=std::filesystem::canonical(DREAMSCAPES_TEST_RESOURCES)/"test/video/review-four-audio-streams.mp4";
        good(multiPlayer->load(multiPath.string(),13));good(multiPlayer->play());run();
        check(tasks.size()==1,"Multiple audio tracks occupied separate shared preview tasks");
        auto audioGroup=std::move(tasks.front());tasks.clear();
        std::jthread audioThread([task=std::move(audioGroup)]() mutable {task();});
        {std::unique_lock lock(audioMutex);
            check(audioWake.wait_for(lock,std::chrono::seconds(3),[&]{return activeTracks==4;}),
                  "The grouped audio tracks did not all begin");}
        now+=std::chrono::milliseconds(100);good(multiPlayer->advance());
        check(tasks.size()==1,"Active audio prevented the next preview frame request");run();
        check(multiFrame && multiError.empty(),"Active audio prevented the next preview frame");
        good(multiPlayer->pause());audioThread.join();multiPlayer->close();
        ii::runtime::EventLoop::Sender expired;
        {ii::runtime::EventLoop shortLived;expired=shortLived.sender();}
        bool rejected=false;
        try {(void)NativeReviewVideoPlayback::create(expired,[](ii::runtime::Task){return true;},[]{return ii::runtime::Clock::now();});}
        catch(const std::exception &){rejected=true;}
        check(rejected,"An expired event loop was accepted by the preview player");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
