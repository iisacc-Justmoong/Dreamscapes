#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include "Dreamscapes/ViewModels/Native/GenerationDraft.h"
#include <Serialization/IiscCodec.h>
#include <iiFileProvider>
#include <iiVisualCodec/VideoCodec.h>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
}
// Exercise the actual current video-generation defaults, including their
// complete frame sequence, without requiring a model or launching the app.
int main(){
    using namespace dreamscapes;using namespace dreamscapes::native;
    try {
        iiFileProvider::native::TemporaryDirectory temporary(std::filesystem::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(temporary.isValid(),"Cannot create the default video fixture");
        const auto defaults=vm::videoDefaults({});
        const auto width=static_cast<std::uint32_t>(vm::number(vm::get(defaults,"width")));
        const auto height=static_cast<std::uint32_t>(vm::number(vm::get(defaults,"height")));
        const auto fps=static_cast<int>(vm::number(vm::get(defaults,"fps")));
        const auto count=static_cast<int>(std::lround(vm::number(vm::get(defaults,"duration"))*fps));
        check(width && height && fps>0 && count>0,"Video defaults are invalid");
        const auto pixelBytes=std::size_t(width)*height*4;
        std::vector<std::uint8_t> pixels(pixelBytes,0x60);
        for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=0xff;
        std::vector<ii::visual::video::FrameView> frames;
        for(int i=0;i<count;++i)frames.push_back({{width,height,ii::visual::image::PixelFormat::rgba8,0,pixels},i,1});
        ii::visual::video::EncodeOptions options;options.container=ii::visual::video::Container::mp4;
        options.codec=ii::visual::video::Codec::h264;options.time_base={1,fps};
        const auto encoded=ii::visual::video::encode(frames,options);
        if(!encoded)throw std::runtime_error(encoded.error().message);
        const auto path=temporary.path()/"default.mp4";
        iiFileProvider::native::File::write(path,std::string(reinterpret_cast<const char *>(encoded->data()),encoded->size()));
        auto result=importCanvasVideo(path,{},temporary.path());
        if(!result)throw std::runtime_error("Default video could not open in the editor: "+result.error().message);
        const auto &document=result->document;
        const auto *video=document.assets.size()==1?std::get_if<iiSharedCanvas::VideoAsset>(&document.assets.front()):nullptr;
        check(video && video->encoded && video->encoded->frameCount==std::uint32_t(count) && video->frames.empty() &&
              document.timeline.frameRate.numerator==std::uint32_t(fps) &&
              document.timeline.frameCount==std::uint32_t(count) && document.artboards.size()==1,
              "Default generation lost its frames, rate or target artboard");
        const auto saved=createCanvasFile(temporary.path()/"default.iisc",document,result->media);
        check(bool(saved) && bool(openCanvasFile(temporary.path()/"default.iisc")),
              "Default generated video cannot be saved as an editor document");
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
