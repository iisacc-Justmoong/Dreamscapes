#include "Dreamscapes/Native/NativeArtboardExport.h"
#include <iiVisualCodec/VideoCodec.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
}
int main(){
    using namespace dreamscapes::native;using namespace iiSharedCanvas;
    try {
        Document document;document.extent={40,16};document.timeline={{24,1},2};
        document.artboards={Artboard{"a","Movie",{{0,0},{16,16}},0xff000000,true},
                            Artboard{"b","Other",{{20,0},{16,16}},0xff00ff00,true}};
        document.assets.emplace_back(RasterAsset{"red",makeRasterLayer(16,16,0xffff0000)});
        document.assets.emplace_back(RasterAsset{"blue",makeRasterLayer(16,16,0xff0000ff)});
        LayerProperties properties{"animation","Animation"};properties.artboardId="a";
        document.layers.emplace_back(DynamicBitmapLayer{properties,KeyframedSource{{0,1}}});
        document.frames={{0,{{"animation","red"}}},{1,{{"animation","blue"}}}};
        document.audioAssets.push_back({"sound",48000,1,std::vector<std::int16_t>(4000,16384)});
        document.audioTracks.push_back({"track","Audio",false,0,{{"clip","Clip","sound",0,2,0,0,true}}});
        const auto original=document;
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;options.outputExtent=CanvasExtent{16,16};
        const auto output=take(renderArtboardExports(document,0,{"a"},options));
        check(output.size()==1 && output.front().filename=="Movie.mp4","Video profile did not produce an MP4 file");
        const auto decoded=ii::visual::video::decode(output.front().bytes);
        check(decoded && decoded->frames.size()==2 && decoded->info.width==16 && decoded->info.height==16 &&
              decoded->frames[0].image.rgba[0]>150 && decoded->frames[1].image.rgba[2]>150,
              "Video export did not preserve artboard isolation or timeline frame order");
        const auto streams=ii::visual::video::inspect_streams(output.front().bytes);
        const auto audio=ii::visual::video::decode_audio(output.front().bytes,1);
        check(streams && streams->audio==1 && audio && audio->sample_rate==48000 && audio->channels==2,
              "The video did not contain the timeline audio stream");
        bool audible=false;for(const auto &chunk:audio->chunks)for(float sample:chunk.samples)if(std::abs(sample)>.1f)audible=true;
        check(audible,"The exported audio stream did not contain the timeline sound");
        options.numberedFiles=true;
        const auto many=take(renderArtboardExports(document,0,{"b","a"},options));
        check(many.size()==2 && many[0].filename=="01-Other.mp4" && many[1].filename=="02-Movie.mp4" &&
              document.artboards==original.artboards && document.layers.size()==original.layers.size(),
              "Video export lost selection order, numbering, or changed the document");
        Document longer;longer.extent={1920,1080};longer.timeline={{24,1},65};
        longer.artboards={Artboard{"wide","Wide",{{0,0},{1920,1080}},0xff000000,true}};
        longer.audioAssets.push_back({"long-sound",48000,1,std::vector<std::int16_t>(130000,8192)});
        longer.audioTracks.push_back({"long-track","Audio",false,0,{{"long-clip","Clip","long-sound",0,65,0,0,true}}});
        ArtboardExportOptions originalVideo;originalVideo.format=ArtboardExportFormat::mp4;
        const auto longerOutput=renderArtboardExports(longer,0,{"wide"},originalVideo);
        if (!longerOutput) std::cerr<<longerOutput.error().message<<'\n';
        check(bool(longerOutput),"A short full-HD timeline exceeded the export memory budget");
        const auto longerInfo=ii::visual::video::inspect(longerOutput->front().bytes);
        const auto longerStreams=ii::visual::video::inspect_streams(longerOutput->front().bytes);
        check(longerInfo && longerInfo->width==1920 && longerInfo->height==1080 && longerInfo->time_base.denominator>0 &&
              std::abs(double(longerInfo->duration)*longerInfo->time_base.numerator/longerInfo->time_base.denominator-65.0/24)<0.05 &&
              longerStreams && longerStreams->audio==1,
              "The longer video lost its canvas dimensions, timeline or audio");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
