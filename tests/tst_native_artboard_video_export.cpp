#include "Dreamscapes/Native/NativeArtboardExport.h"
#include <iiVisualCodec/VideoCodec.h>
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
        const auto original=document;
        ArtboardExportOptions options;options.format=ArtboardExportFormat::mp4;options.outputExtent=CanvasExtent{16,16};
        const auto output=take(renderArtboardExports(document,0,{"a"},options));
        check(output.size()==1 && output.front().filename=="Movie.mp4","Video profile did not produce an MP4 file");
        const auto decoded=ii::visual::video::decode(output.front().bytes);
        check(decoded && decoded->frames.size()==2 && decoded->info.width==16 && decoded->info.height==16 &&
              decoded->frames[0].image.rgba[0]>150 && decoded->frames[1].image.rgba[2]>150,
              "Video export did not preserve artboard isolation or timeline frame order");
        check(!renderArtboardExports(document,0,{"a","b"},options) && document.artboards==original.artboards &&
              document.layers.size()==original.layers.size(),"Video export accepted several boards or modified the document");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
