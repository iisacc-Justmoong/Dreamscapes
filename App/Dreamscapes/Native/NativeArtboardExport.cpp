#include "NativeArtboardExport.h"
#include <Render/FrameRenderer.h>
#include <iiVisualCodec/ImageCodec.h>
#if DREAMSCAPES_VIDEO_EXPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <set>

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
// Keep UTF-8 names legible while removing separators and names that have
// special filesystem meaning. The output is a single relative path component.
std::string exportName(std::string name) {
    for (auto &c:name) {
        const auto byte=static_cast<unsigned char>(c);
        if (byte<32 || c=='/' || c=='\\' || c==':' || c=='*' || c=='?' || c=='"' || c=='<' || c=='>' || c=='|') c='_';
    }
    while (!name.empty() && (name.front()=='.' || name.front()==' ')) name.erase(name.begin());
    while (!name.empty() && (name.back()=='.' || name.back()==' ')) name.pop_back();
    if (name.empty()) name="Artboard";
    constexpr std::size_t maximumNameBytes=180;
    if (name.size()>maximumNameBytes) {
        name.resize(maximumNameBytes);
        while (!name.empty() && !ii::core::valid_utf8(name)) name.pop_back();
    }
    auto folded=name;
    std::ranges::transform(folded,folded.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
    const auto dot=folded.find('.');const auto stem=folded.substr(0,dot);
    if (stem=="CON" || stem=="PRN" || stem=="AUX" || stem=="NUL" ||
        (stem.size()==4 && (stem.starts_with("COM") || stem.starts_with("LPT")) && stem[3]>='1' && stem[3]<='9'))
        name.insert(name.begin(),'_');
    return name;
}
std::string fold(std::string text) {
    std::ranges::transform(text,text.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return text;
}
// The output buffer is straight-alpha RGBA and belongs to the caller. Uniform
// scaling and transparent padding use the same policy for PNG and video.
ii::core::Result<std::vector<std::uint8_t>> renderPixels(const iiSharedCanvas::Document &document,
    iiSharedCanvas::FrameIndex frame,const iiSharedCanvas::Artboard &board,
    iiSharedCanvas::CanvasExtent extent,bool resized) {
    using namespace iiSharedCanvas;
    const auto source=board.region.extent;
    const ii::visual::image::Limits limits;
    if (source.width<=0 || source.height<=0 || extent.width<=0 || extent.height<=0 ||
        std::uint64_t(extent.width)>limits.dimension || std::uint64_t(extent.height)>limits.dimension)
        return ii::core::fail(ErrorCode::out_of_range,"An artboard exceeds the image size limit");
    const auto pixels=std::uint64_t(extent.width)*std::uint64_t(extent.height);
    if (pixels>limits.pixel_bytes/4 || pixels>std::numeric_limits<std::size_t>::max()/4)
        return ii::core::fail(ErrorCode::out_of_range,"The artboard exceeds the export pixel limit");
    CanvasExtent fitted=source;
    if (resized) {
        const auto scale=std::min(double(extent.width)/double(source.width),double(extent.height)/double(source.height));
        fitted.width=std::clamp<decltype(fitted.width)>(std::lround(double(source.width)*scale),1,extent.width);
        fitted.height=std::clamp<decltype(fitted.height)>(std::lround(double(source.height)*scale),1,extent.height);
    }
    const auto rendered=resized?renderArtboard(document,frame,board.id,fitted,RasterSampling::Smooth)
                                :renderArtboard(document,frame,board.id);
    if (!rendered.ok()) return ii::core::fail(ErrorCode::failed,rendered.message.empty()?"Cannot render the artboard":rendered.message);
    if (rendered.pixels.width!=fitted.width || rendered.pixels.height!=fitted.height ||
        rendered.pixels.pixels.size()!=std::uint64_t(fitted.width)*std::uint64_t(fitted.height))
        return ii::core::fail(ErrorCode::failed,"Artboard renderer returned invalid pixels");
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(pixels)*4,0);
    const auto left=(extent.width-fitted.width)/2,top=(extent.height-fitted.height)/2;
    for (decltype(fitted.height) y=0;y<fitted.height;++y) for (decltype(fitted.width) x=0;x<fitted.width;++x) {
        const auto pixel=rendered.pixels.pixels[static_cast<std::size_t>(y)*fitted.width+x];
        const auto offset=(static_cast<std::size_t>(top+y)*extent.width+left+x)*4;
        rgba[offset]=static_cast<std::uint8_t>(pixel>>16);rgba[offset+1]=static_cast<std::uint8_t>(pixel>>8);
        rgba[offset+2]=static_cast<std::uint8_t>(pixel);rgba[offset+3]=static_cast<std::uint8_t>(pixel>>24);
    }
    return rgba;
}
}
bool videoExportAvailable() noexcept {
#if DREAMSCAPES_VIDEO_EXPORT
    try {
        const auto backend=ii::visual::video::backend_info();
        return backend.license.find("LGPL")!=std::string::npos &&
               backend.configuration.find("--enable-gpl")==std::string::npos &&
               backend.configuration.find("--enable-nonfree")==std::string::npos;
    } catch (...) {return false;}
#else
    return false;
#endif
}
ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &document,iiSharedCanvas::FrameIndex frame,const std::vector<std::string> &ids,
    const ArtboardExportOptions &options) {
    using namespace iiSharedCanvas;
    if (ids.empty() || frame>=document.timeline.frameCount)
        return ii::core::fail(ErrorCode::invalid_argument,"Select artboards and a valid frame to export");
    try {
#if DREAMSCAPES_VIDEO_EXPORT
        if (options.format==ArtboardExportFormat::mp4) {
            if (ids.size()!=1 || !videoExportAvailable())
                return ii::core::fail(ErrorCode::unsupported,"Select one artboard and an available video encoder");
            const auto *board=findArtboard(document,ids.front());
            if (!board) return ii::core::fail(ErrorCode::invalid_argument,"The export artboard is unavailable");
            const auto extent=options.outputExtent.value_or(board->region.extent);
            const ii::visual::video::Limits limits;
            const auto count=document.timeline.frameCount;const auto rate=document.timeline.frameRate;
            if (extent.width<=0 || extent.height<=0 || std::uint64_t(extent.width)>limits.image.dimension ||
                std::uint64_t(extent.height)>limits.image.dimension || count==0 || count>limits.frames ||
                !rate.numerator || !rate.denominator || rate.numerator>std::numeric_limits<int>::max() ||
                rate.denominator>std::numeric_limits<int>::max())
                return ii::core::fail(ErrorCode::out_of_range,"Video dimensions, frame count or frame rate are invalid");
            const auto bytes=std::uint64_t(extent.width)*std::uint64_t(extent.height)*4;
            if (bytes>limits.image.pixel_bytes || bytes>limits.decoded_bytes/count)
                return ii::core::fail(ErrorCode::out_of_range,"Video frames exceed the export memory limit");
            std::vector<std::vector<std::uint8_t>> pixels;pixels.reserve(count);
            std::vector<ii::visual::video::FrameView> frames;frames.reserve(count);
            for (FrameIndex index=0;index<count;++index) {
                auto rgba=renderPixels(document,index,*board,extent,options.outputExtent.has_value());
                if (!rgba) return std::unexpected(rgba.error());
                // H.264 has no alpha. Explicit black compositing avoids
                // leaking undefined RGB from fully transparent source pixels.
                for (std::size_t at=0;at<rgba->size();at+=4) {
                    const auto alpha=std::uint32_t((*rgba)[at+3]);
                    for (std::size_t channel=0;channel<3;++channel)
                        (*rgba)[at+channel]=static_cast<std::uint8_t>((std::uint32_t((*rgba)[at+channel])*alpha+127)/255);
                    (*rgba)[at+3]=255;
                }
                pixels.push_back(std::move(*rgba));
                frames.push_back({{static_cast<std::uint32_t>(extent.width),static_cast<std::uint32_t>(extent.height),
                    ii::visual::image::PixelFormat::rgba8,0,pixels.back()},index,1});
            }
            ii::visual::video::EncodeOptions codec;codec.container=ii::visual::video::Container::mp4;
            codec.codec=ii::visual::video::Codec::h264;
            codec.time_base={static_cast<int>(rate.denominator),static_cast<int>(rate.numerator)};
            auto encoded=ii::visual::video::encode(frames,codec,limits);
            if (!encoded) return ii::core::fail(ErrorCode::failed,encoded.error().message.empty()?"Cannot encode the video":encoded.error().message);
            auto name=exportName(board->name);if(options.numberedFiles)name="01-"+name;
            return std::vector<EncodedArtboard>{{ids.front(),std::move(name)+".mp4",std::move(*encoded)}};
        }
#else
        if (options.format==ArtboardExportFormat::mp4)
            return ii::core::fail(ErrorCode::unsupported,"Video export is unavailable in this build");
#endif
        if (options.format!=ArtboardExportFormat::png)
            return ii::core::fail(ErrorCode::invalid_argument,"Unknown artboard export format");
        ii::visual::image::Limits limits;
        std::uint64_t totalPixels=0;
        std::set<std::string,std::less<>> selected,names;
        std::vector<EncodedArtboard> output;output.reserve(ids.size());
        for (const auto &id:ids) {
            const auto *board=findArtboard(document,id);
            if (id.empty() || !board || !selected.insert(id).second)
                return ii::core::fail(ErrorCode::invalid_argument,"An export artboard is missing or duplicated");
            const auto source=board->region.extent;
            const auto extent=options.outputExtent.value_or(source);
            if (source.width<=0 || source.height<=0 || extent.width<=0 || extent.height<=0 ||
                std::uint64_t(extent.width)>limits.dimension || std::uint64_t(extent.height)>limits.dimension)
                return ii::core::fail(ErrorCode::out_of_range,"An artboard exceeds the image size limit");
            const auto pixels=std::uint64_t(extent.width)*std::uint64_t(extent.height);
            if (pixels>limits.pixel_bytes/4 || totalPixels>limits.pixel_bytes/4-pixels ||
                pixels>std::numeric_limits<std::size_t>::max()/4)
                return ii::core::fail(ErrorCode::out_of_range,"Selected artboards exceed the export pixel limit");
            totalPixels+=pixels;
            auto rgba=renderPixels(document,frame,*board,extent,options.outputExtent.has_value());
            if (!rgba) return std::unexpected(rgba.error());
            auto encoded=ii::visual::image::encode_png({static_cast<std::uint32_t>(extent.width),
                static_cast<std::uint32_t>(extent.height),ii::visual::image::PixelFormat::rgba8,0,*rgba},limits);
            if (!encoded) return ii::core::fail(ErrorCode::failed,encoded.error().message.empty()?"Cannot encode the artboard":encoded.error().message);
            auto base=exportName(board->name);
            if (options.numberedFiles) {
                auto number=std::to_string(output.size()+1);
                const auto digits=std::max<std::size_t>(2,std::to_string(ids.size()).size());
                number.insert(0,digits-number.size(),'0');
                base=number+"-"+base;
            }
            auto name=base+".png";
            for (std::uint64_t suffix=2;!names.insert(fold(name)).second;++suffix) {
                if (suffix==std::numeric_limits<std::uint64_t>::max())
                    return ii::core::fail(ErrorCode::out_of_range,"Export filenames are exhausted");
                name=base+"-"+std::to_string(suffix)+".png";
            }
            output.push_back({id,std::move(name),std::move(*encoded)});
        }
        return output;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot prepare artboard exports",std::current_exception());}
}
} // namespace dreamscapes::native
