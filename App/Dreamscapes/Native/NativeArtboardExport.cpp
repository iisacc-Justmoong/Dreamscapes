#include "NativeArtboardExport.h"
#include <Render/FrameRenderer.h>
#include <iiVisualCodec/ImageCodec.h>
#if DREAMSCAPES_VIDEO_EXPORT
#include "Dreamscapes/Views/Editor/NativeTimelineAudio.h"
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>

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
    iiSharedCanvas::CanvasExtent extent,bool resized,const DocumentMediaRead &media,
    const std::function<bool()> &cancelled={}) {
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
    auto resolved=resolveDocumentVideo(document,frame,media,cancelled);
    if (!resolved.error.empty()) return ii::core::fail(ErrorCode::failed,resolved.error);
    std::vector<FrameBitmapOverlay> overlays;overlays.reserve(resolved.frames.size());
    for (const auto &value:resolved.frames)
        overlays.push_back({value.assetId,{},value.layerId,FrameResolvedVideo{value.sourceFrame,&value.pixels}});
    const auto rendered=renderArtboardRegion(document,frame,board.id,board.region,fitted,
                                             resized?RasterSampling::Smooth:RasterSampling::Nearest,overlays);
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
ii::core::Result<std::vector<std::string>> artboardExportFilenames(
    const iiSharedCanvas::Document &document,const std::vector<ArtboardExportSelection> &selection,
    const ArtboardExportOptions &options) {
    using namespace iiSharedCanvas;
    if (selection.empty() || !document.timeline.frameCount ||
        (options.numberedFiles && (!options.firstSequence ||
            selection.size()-1>std::numeric_limits<std::size_t>::max()-options.firstSequence)))
        return ii::core::fail(ErrorCode::invalid_argument,"Select canvases and a valid output sequence");
    if (options.format!=ArtboardExportFormat::png && options.format!=ArtboardExportFormat::mp4)
        return ii::core::fail(ErrorCode::invalid_argument,"Unknown canvas export format");
    try {
        std::set<std::string,std::less<>> selected,names;
        std::vector<std::string> result;result.reserve(selection.size());
        for (const auto &item:selection) {
            const auto *board=findArtboard(document,item.id);
            if (item.id.empty() || !board || item.frame>=document.timeline.frameCount || !selected.insert(item.id).second)
                return ii::core::fail(ErrorCode::invalid_argument,"An export canvas or frame is missing or duplicated");
            auto base=exportName(board->name);
            if (options.numberedFiles) {
                auto number=std::to_string(options.firstSequence+result.size());
                if (number.size()<2) number.insert(0,2-number.size(),'0');
                base=number+"-"+base;
            }
            const std::string extension=options.format==ArtboardExportFormat::mp4?".mp4":".png";
            auto name=base+extension;
            for (std::uint64_t suffix=2;!names.insert(fold(name)).second;++suffix) {
                if (suffix==std::numeric_limits<std::uint64_t>::max())
                    return ii::core::fail(ErrorCode::out_of_range,"Export filenames exhausted");
                name=base+"-"+std::to_string(suffix)+extension;
            }
            result.push_back(std::move(name));
        }
        return result;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot prepare export filenames",std::current_exception());}
}

ii::core::Result<void> streamArtboardVideo(const iiSharedCanvas::Document &document,
    const ArtboardExportSelection &selection,const ArtboardExportOptions &options,
    const ArtboardVideoOutput &output,const std::function<bool()> &canceled,const DocumentMediaRead &media) {
#if DREAMSCAPES_VIDEO_EXPORT
    using namespace iiSharedCanvas;
    namespace video=ii::visual::video;
    namespace image=ii::visual::image;
    if (options.format!=ArtboardExportFormat::mp4 || !output.write || !output.seek)
        return ii::core::fail(ErrorCode::invalid_argument,"A seekable video output is required");
    if (!videoExportAvailable()) return ii::core::fail(ErrorCode::unsupported,"Video encoder is unavailable");
    const auto *board=findArtboard(document,selection.id);
    const auto count=document.timeline.frameCount;const auto rate=document.timeline.frameRate;
    if (!board || !count || selection.frame>=count || !rate.numerator || !rate.denominator ||
        rate.numerator>std::numeric_limits<int>::max() || rate.denominator>std::numeric_limits<int>::max())
        return ii::core::fail(ErrorCode::invalid_argument,"The video canvas, timeline or rate is invalid");
    try {
        const auto extent=options.outputExtent.value_or(board->region.extent);
        const video::Limits limits;
        if (extent.width<=0 || extent.height<=0 || std::uint64_t(extent.width)>limits.image.dimension ||
            std::uint64_t(extent.height)>limits.image.dimension)
            return ii::core::fail(ErrorCode::out_of_range,"Video dimensions are invalid");
        for (const auto &track:document.audioTracks) if (!track.muted) for (const auto &clip:track.clips)
            if (clip.enabled && clip.startFrame<count) {
                const auto *asset=findAudioAsset(document,clip.assetId);
                if (!asset || !asset->sampleRate || !asset->channelCount || asset->channelCount>2 ||
                    (asset->encoded ? !media : asset->samples.empty() || asset->samples.size()%asset->channelCount))
                    return ii::core::fail(ErrorCode::unsupported,"An audible timeline clip has unsupported or missing audio");
            }
        auto borrowed=std::shared_ptr<const Document>(&document,[](const Document*){});
        auto mixed=editor::TimelineAudioMixer::create(std::move(borrowed),0,media,canceled);
        if (!mixed) return std::unexpected(mixed.error());
        std::optional<video::StreamAudio> audio;
        if (mixed->hasContent()) {
            audio=video::StreamAudio{editor::timelineAudioRate,2,mixed->frameCount(),192000,
                [&](std::uint64_t first,std::span<float> samples)->video::Result<void> {
                    auto result=mixed->mix(first,samples);
                    if (!result) return std::unexpected(image::Error{image::ErrorCode::codec_failure,result.error().message});
                    return {};
                }};
        }
        video::FrameProducer produce=[&](std::size_t index)->video::Result<image::Image> {
            auto rgba=renderPixels(document,static_cast<FrameIndex>(index),*board,extent,options.outputExtent.has_value(),media,canceled);
            if (!rgba) return std::unexpected(image::Error{image::ErrorCode::codec_failure,rgba.error().message});
            for (std::size_t at=0;at<rgba->size();at+=4) {
                const auto alpha=std::uint32_t((*rgba)[at+3]);
                for (std::size_t channel=0;channel<3;++channel)
                    (*rgba)[at+channel]=static_cast<std::uint8_t>((std::uint32_t((*rgba)[at+channel])*alpha+127)/255);
                (*rgba)[at+3]=255;
            }
            return image::Image{static_cast<std::uint32_t>(extent.width),
                static_cast<std::uint32_t>(extent.height),std::move(*rgba)};
        };
        video::StreamOutput sink{
            [&](std::span<const std::uint8_t> bytes)->video::Result<void> {
                auto result=output.write(bytes);
                if (!result) return std::unexpected(image::Error{image::ErrorCode::codec_failure,result.error().message});
                return {};
            },
            [&](std::uint64_t offset)->video::Result<void> {
                auto result=output.seek(offset);
                if (!result) return std::unexpected(image::Error{image::ErrorCode::codec_failure,result.error().message});
                return {};
            }};
        video::EncodeOptions codec;codec.container=video::Container::mp4;codec.codec=video::Codec::h264;
        codec.time_base={static_cast<int>(rate.denominator),static_cast<int>(rate.numerator)};
        auto encoded=video::encode_sequence_stream(static_cast<std::uint32_t>(extent.width),
            static_cast<std::uint32_t>(extent.height),count,produce,sink,std::move(audio),codec,limits,canceled);
        if (!encoded) return ii::core::fail(encoded.error().code==image::ErrorCode::cancelled?ErrorCode::cancelled:
            encoded.error().code==image::ErrorCode::limit_exceeded?ErrorCode::out_of_range:ErrorCode::failed,
            encoded.error().message.empty()?"Cannot encode the video":encoded.error().message);
        return {};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot stream the video",std::current_exception());}
#else
    (void)document;(void)selection;(void)options;(void)output;(void)canceled;(void)media;
    return ii::core::fail(ErrorCode::unsupported,"Video export is unavailable in this build");
#endif
}
ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &document,iiSharedCanvas::FrameIndex frame,const std::vector<std::string> &ids,
    const ArtboardExportOptions &options,const DocumentMediaRead &media) {
    std::vector<ArtboardExportSelection> selection;selection.reserve(ids.size());
    for (const auto &id:ids) selection.push_back({id,frame});
    return renderArtboardExports(document,selection,options,media);
}

ii::core::Result<std::vector<EncodedArtboard>> renderArtboardExports(
    const iiSharedCanvas::Document &document,const std::vector<ArtboardExportSelection> &selection,
    const ArtboardExportOptions &options,const DocumentMediaRead &media) {
    using namespace iiSharedCanvas;
    if (selection.empty() || !document.timeline.frameCount ||
        (options.numberedFiles && (!options.firstSequence || selection.size()-1>std::numeric_limits<std::size_t>::max()-options.firstSequence)))
        return ii::core::fail(ErrorCode::invalid_argument,"Select canvases and a valid output sequence");
    try {
        auto names=artboardExportFilenames(document,selection,options);
        if (!names) return std::unexpected(names.error());
        std::vector<EncodedArtboard> output;output.reserve(selection.size());
        auto filename=[&](const Artboard &,std::string_view) {return (*names)[output.size()];};
#if DREAMSCAPES_VIDEO_EXPORT
        if (options.format==ArtboardExportFormat::mp4) {
            if (!videoExportAvailable()) return ii::core::fail(ErrorCode::unsupported,"Video encoder is unavailable");
            const auto count=document.timeline.frameCount;const auto rate=document.timeline.frameRate;
            const ii::visual::video::Limits limits;
            if (count>limits.frames || !rate.numerator || !rate.denominator ||
                rate.numerator>std::numeric_limits<int>::max() || rate.denominator>std::numeric_limits<int>::max())
                return ii::core::fail(ErrorCode::out_of_range,"Video frame count or rate is invalid");
            std::vector<float> audioSamples;
            if (!document.audioTracks.empty()) {
                for (const auto &track:document.audioTracks) if (!track.muted) for (const auto &clip:track.clips)
                    if (clip.enabled && clip.startFrame<count) {
                        const auto *asset=findAudioAsset(document,clip.assetId);
                        if (!asset || !asset->sampleRate || !asset->channelCount || asset->channelCount>2 ||
                            (asset->encoded ? !media : asset->samples.empty() || asset->samples.size()%asset->channelCount))
                            return ii::core::fail(ErrorCode::unsupported,"An audible timeline clip has unsupported or missing audio");
                    }
                // The mixer keeps this non-owning handle only inside the synchronous
                // render call; its caller keeps the immutable document alive.
                auto borrowed=std::shared_ptr<const Document>(&document,[](const Document*){});
                auto mixer=editor::TimelineAudioMixer::create(std::move(borrowed),0,media);
                if (!mixer) return std::unexpected(mixer.error());
                if (mixer->hasContent()) {
                    const auto frames=mixer->frameCount();
                    if (frames>ii::visual::video::AudioLimits{}.sample_frames ||
                        frames>limits.decoded_bytes/(2*sizeof(float)))
                        return ii::core::fail(ErrorCode::out_of_range,"Timeline audio exceeds the export memory limit");
                    audioSamples.resize(static_cast<std::size_t>(frames)*2);
                    for (std::uint64_t first=0;first<frames;) {
                        const auto length=std::min<std::uint64_t>(8192,frames-first);
                        auto block=std::span<float>(audioSamples.data()+static_cast<std::size_t>(first)*2,static_cast<std::size_t>(length)*2);
                        if (auto mixed=mixer->mix(first,block);!mixed) return std::unexpected(mixed.error());
                        first+=length;
                    }
                }
            }
            std::size_t totalOutput=0;
            for (const auto &item:selection) {
                const auto &board=*findArtboard(document,item.id);
                const auto extent=options.outputExtent.value_or(board.region.extent);
                if (extent.width<=0 || extent.height<=0 || std::uint64_t(extent.width)>limits.image.dimension ||
                    std::uint64_t(extent.height)>limits.image.dimension)
                    return ii::core::fail(ErrorCode::out_of_range,"Video dimensions are invalid");
                const auto bytes=std::uint64_t(extent.width)*std::uint64_t(extent.height)*4;
                const auto audioBytes=audioSamples.size()*sizeof(float);
                if (bytes>limits.image.pixel_bytes || audioBytes>limits.decoded_bytes ||
                    bytes>(limits.decoded_bytes-audioBytes)/(count>1?2:1))
                    return ii::core::fail(ErrorCode::out_of_range,"Video frames and audio exceed the export memory limit");
                // Rendering stays synchronous against the immutable snapshot;
                // the codec requests one frame at a time in timeline order.
                ii::visual::video::FrameProducer produce=[&](std::size_t index)->ii::visual::video::Result<ii::visual::image::Image> {
                    auto rgba=renderPixels(document,static_cast<FrameIndex>(index),board,extent,options.outputExtent.has_value(),media);
                    if (!rgba) return std::unexpected(ii::visual::image::Error{
                        ii::visual::image::ErrorCode::codec_failure,rgba.error().message});
                    // H.264 has no alpha; composite explicitly against black.
                    for (std::size_t at=0;at<rgba->size();at+=4) {
                        const auto alpha=std::uint32_t((*rgba)[at+3]);
                        for (std::size_t channel=0;channel<3;++channel)
                            (*rgba)[at+channel]=static_cast<std::uint8_t>((std::uint32_t((*rgba)[at+channel])*alpha+127)/255);
                        (*rgba)[at+3]=255;
                    }
                    return ii::visual::image::Image{static_cast<std::uint32_t>(extent.width),
                        static_cast<std::uint32_t>(extent.height),std::move(*rgba)};
                };
                ii::visual::video::EncodeOptions codec;codec.container=ii::visual::video::Container::mp4;
                codec.codec=ii::visual::video::Codec::h264;
                codec.time_base={static_cast<int>(rate.denominator),static_cast<int>(rate.numerator)};
                std::optional<ii::visual::video::AudioView> audio;
                if (!audioSamples.empty()) audio=ii::visual::video::AudioView{audioSamples,editor::timelineAudioRate,2};
                auto encoded=ii::visual::video::encode_sequence(static_cast<std::uint32_t>(extent.width),
                    static_cast<std::uint32_t>(extent.height),count,produce,audio,codec,limits);
                if (!encoded) return ii::core::fail(ErrorCode::failed,encoded.error().message.empty()?"Cannot encode the video":encoded.error().message);
                if (encoded->size()>limits.output_bytes-totalOutput)
                    return ii::core::fail(ErrorCode::out_of_range,"Encoded videos exceed the output memory limit");
                totalOutput+=encoded->size();
                output.push_back({item.id,filename(board,".mp4"),std::move(*encoded)});
            }
            return output;
        }
#else
        if (options.format==ArtboardExportFormat::mp4)
            return ii::core::fail(ErrorCode::unsupported,"Video export is unavailable in this build");
#endif
        ii::visual::image::Limits limits;
        std::uint64_t totalPixels=0;
        for (const auto &item:selection) {
            const auto &board=*findArtboard(document,item.id);
            const auto source=board.region.extent;const auto extent=options.outputExtent.value_or(source);
            if (source.width<=0 || source.height<=0 || extent.width<=0 || extent.height<=0 ||
                std::uint64_t(extent.width)>limits.dimension || std::uint64_t(extent.height)>limits.dimension)
                return ii::core::fail(ErrorCode::out_of_range,"A canvas exceeds the image size limit");
            const auto pixels=std::uint64_t(extent.width)*std::uint64_t(extent.height);
            if (pixels>limits.pixel_bytes/4 || totalPixels>limits.pixel_bytes/4-pixels ||
                pixels>std::numeric_limits<std::size_t>::max()/4)
                return ii::core::fail(ErrorCode::out_of_range,"Selected canvases exceed the export pixel limit");
            totalPixels+=pixels;
            auto rgba=renderPixels(document,item.frame,board,extent,options.outputExtent.has_value(),media);
            if (!rgba) return std::unexpected(rgba.error());
            auto encoded=ii::visual::image::encode_png({static_cast<std::uint32_t>(extent.width),
                static_cast<std::uint32_t>(extent.height),ii::visual::image::PixelFormat::rgba8,0,*rgba},limits);
            if (!encoded) return ii::core::fail(ErrorCode::failed,encoded.error().message.empty()?"Cannot encode the canvas":encoded.error().message);
            output.push_back({item.id,filename(board,".png"),std::move(*encoded)});
        }
        return output;
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot prepare canvas exports",std::current_exception());}
}
} // namespace dreamscapes::native
