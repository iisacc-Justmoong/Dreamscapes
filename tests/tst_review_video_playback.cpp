#include "Dreamscapes/Native/NativeArtboardExport.h"
#include "Dreamscapes/Views/Result/NativeReviewVideoPlayback.h"
#include <iiFileProvider>
#include <filesystem>
#include <iostream>
#include <stdexcept>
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
        auto task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();
        check(current==7 && state==ReviewPlaybackState::playing && frame && frame->rgba()[0]>150 && duration>=166,
              "Review did not present the first video frame and timing");
        now+=std::chrono::milliseconds(90);good(player->advance());
        check(frame && frame->rgba()[2]>150,"Playback did not advance to the second frame");
        good(player->pause());check(state==ReviewPlaybackState::paused,"Pause did not preserve the current frame");
        good(player->replay());check(state==ReviewPlaybackState::playing && frame->rgba()[0]>150,"Replay did not restart");
        good(player->stop());check(!player->play(),"Stopped video remained playable");
        good(player->load(path.string(),8));good(player->play());
        check(tasks.size()==1,"Replacement preview was not queued");
        const auto priorFrame=frame;
        good(player->stop());task=std::move(tasks.front());tasks.clear();task();(void)loop.poll();
        check(current==8 && frame==priorFrame && failure.empty(),"A stopped preview delivered a stale frame or error");
        check(!player->load("relative.mp4",9),"A relative media path was accepted");
        player->close();
        ii::runtime::EventLoop::Sender expired;
        {ii::runtime::EventLoop shortLived;expired=shortLived.sender();}
        bool rejected=false;
        try {(void)NativeReviewVideoPlayback::create(expired,[](ii::runtime::Task){return true;},[]{return ii::runtime::Clock::now();});}
        catch(const std::exception &){rejected=true;}
        check(rejected,"An expired event loop was accepted by the preview player");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
