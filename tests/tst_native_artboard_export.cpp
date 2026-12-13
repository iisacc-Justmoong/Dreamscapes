#include "Dreamscapes/Native/NativeArtboardExport.h"
#include <iiVisualCodec/ImageCodec.h>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
template<class T> T take(ii::core::Result<T> value) {
    if (!value) throw std::runtime_error(value.error().message);
    return std::move(*value);
}
}
int main() {
    using namespace iiSharedCanvas;
    using namespace dreamscapes::native;
    try {
        Document document;document.extent={16,16};
        document.artboards={Artboard{"one","../Coast",{{0,0},{2,3}},0xffffffffU,true},
                            Artboard{"two","../Coast",{{4,0},{3,2}},0xff000000U,true}};
        const auto original=document;
        const auto result=take(renderArtboardExports(document,0,{"one","two"}));
        check(result.size()==2 && result[0].id=="one" && result[1].id=="two" &&
              result[0].filename!=result[1].filename && result[0].filename.find('/')==std::string::npos &&
              result[0].filename.ends_with(".png"),"Export names were not safe and unique");
        const auto first=ii::visual::image::decode(result[0].bytes);
        const auto second=ii::visual::image::decode(result[1].bytes);
        check(first && second && first->width==2 && first->height==3 && second->width==3 && second->height==2 &&
              first->rgba[0]==255 && second->rgba[0]==0,"Export did not render each selected artboard separately");
        ArtboardExportOptions fit;fit.outputExtent=CanvasExtent{4,4};
        const auto fitted=take(renderArtboardExports(document,0,{"one"},fit));
        const auto resized=ii::visual::image::decode(fitted.front().bytes);
        check(resized && resized->width==4 && resized->height==4 && resized->rgba[3]==255 &&
              resized->rgba[3*4+3]==0,"Profile export distorted the aspect ratio or failed to pad transparently");
        ArtboardExportOptions sequence;sequence.numberedFiles=true;
        const auto ordered=take(renderArtboardExports(document,0,{"two","one"},sequence));
        check(ordered.size()==2 && ordered[0].id=="two" && ordered[1].id=="one" &&
              ordered[0].filename.starts_with("01-") && ordered[1].filename.starts_with("02-"),
              "Sequence export did not preserve selection order in numbered filenames");
        Document animated;animated.extent={8,4};animated.timeline={{24,1},2};
        animated.artboards={Artboard{"a","First",{{0,0},{2,2}}},Artboard{"b","Second",{{4,0},{2,2}}}};
        animated.assets.emplace_back(RasterAsset{"red",makeRasterLayer(2,2,0xffff0000)});
        animated.assets.emplace_back(RasterAsset{"blue",makeRasterLayer(2,2,0xff0000ff)});
        LayerProperties firstLayer{"layer-a","A"};firstLayer.artboardId="a";
        LayerProperties secondLayer{"layer-b","B"};secondLayer.artboardId="b";
        animated.layers.emplace_back(DynamicBitmapLayer{firstLayer,KeyframedSource{{0,1}}});
        animated.layers.emplace_back(DynamicBitmapLayer{secondLayer,KeyframedSource{{0,1}}});
        animated.frames={{0,{{"layer-a","red"},{"layer-b","red"}}},{1,{{"layer-a","blue"},{"layer-b","blue"}}}};
        const auto chosen=take(renderArtboardExports(animated,std::vector<ArtboardExportSelection>{{"b",1},{"a",0}},sequence));
        const auto chosenFirst=ii::visual::image::decode(chosen[0].bytes),chosenSecond=ii::visual::image::decode(chosen[1].bytes);
        check(chosen.size()==2 && chosen[0].filename=="01-Second.png" && chosen[1].filename=="02-First.png" &&
              chosenFirst && chosenSecond && chosenFirst->rgba[2]==255 && chosenSecond->rgba[0]==255,
              "Each numbered canvas must use its independently selected frame");
        check(!renderArtboardExports(animated,std::vector<ArtboardExportSelection>{{"a",2}},sequence),
              "A frame outside the timeline was accepted");
        ArtboardExportOptions invalid;invalid.outputExtent=CanvasExtent{0,4};
        check(!renderArtboardExports(document,0,{"one"},invalid),"An invalid profile size was accepted");
        check(!renderArtboardExports(document,0,{}) && !renderArtboardExports(document,0,{"missing"}) &&
              !renderArtboardExports(document,0,{"one","one"}) && !renderArtboardExports(document,100,{"one"}),
              "Invalid export requests were accepted");
        check(document.artboards==original.artboards && document.layers.size()==original.layers.size(),
              "Export modified the source document");
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
