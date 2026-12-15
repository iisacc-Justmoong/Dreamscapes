#include "NativeDocumentMedia.h"
#include <Document/CanvasSampling.h>
#if DREAMSCAPES_DOCUMENT_VIDEO
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <array>
#include <bit>
#include <limits>

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
#if DREAMSCAPES_DOCUMENT_VIDEO
namespace video=ii::visual::video;
namespace image=ii::visual::image;

// Portable 64x64 to 128 multiplication and division. Timestamp scaling must
// not overflow merely because a long source has a small time-base fraction;
// only an unrepresentable final uint64 result is rejected.
bool multiplyDivide(std::uint64_t a,std::uint64_t b,std::uint64_t denominator,bool nearest,std::uint64_t &out) {
    if (!denominator) return false;
    constexpr std::uint64_t mask=0xffffffffULL;
    const auto low=(a&mask)*(b&mask),left=(a>>32)*(b&mask),right=(a&mask)*(b>>32),high=(a>>32)*(b>>32);
    const auto middle=(low>>32)+(left&mask)+(right&mask);
    std::uint64_t lo=(low&mask)|(middle<<32),hi=high+(left>>32)+(right>>32)+(middle>>32);
    if (nearest) {const auto before=lo;lo+=denominator/2;if(lo<before && ++hi==0)return false;}
    std::uint64_t remainder=0,quotient=0;
    for (int i=127;i>=0;--i) {
        const auto bit=i>=64 ? (hi>>(i-64))&1U : (lo>>i)&1U;
        bool digit=false;
        if (remainder>=denominator-remainder) {remainder-=denominator-remainder;digit=true;}
        else remainder+=remainder;
        if (bit) {if(remainder==denominator-1){remainder=0;digit=true;}else ++remainder;}
        if (digit) {if(i>=64)return false;quotient|=std::uint64_t{1}<<i;}
    }
    out=quotient;return true;
}
bool addTicks(std::int64_t origin,std::uint64_t delta,std::int64_t &out) {
    const auto allowed=std::uint64_t(std::numeric_limits<std::int64_t>::max())-std::uint64_t(origin);
    if (delta>allowed) return false;
    if (origin>=0) {out=static_cast<std::int64_t>(std::uint64_t(origin)+delta);return true;}
    const auto magnitude=std::uint64_t{0}-std::uint64_t(origin);
    if (delta>=magnitude) out=static_cast<std::int64_t>(delta-magnitude);
    else if (magnitude-delta==std::uint64_t{1}<<63) out=std::numeric_limits<std::int64_t>::min();
    else out=-static_cast<std::int64_t>(magnitude-delta);
    return true;
}

video::StreamInput stream(const DocumentMediaRead &read,std::string id,std::uint64_t length) {
    return {length,[read,id=std::move(id)](std::uint64_t offset,std::span<std::uint8_t> output)->image::Result<std::size_t> {
        auto result=read(id,offset,output);
        if (!result) return std::unexpected(image::Error{image::ErrorCode::codec_failure,result.error().message});
        return *result;
    }};
}
ii::core::Result<void> exact(const DocumentMediaRead &read,std::string_view id,std::uint64_t offset,
                            std::span<std::uint8_t> output) {
    std::size_t copied=0;
    while (copied<output.size()) {
        auto result=read(id,offset+copied,output.subspan(copied));
        if (!result) return std::unexpected(result.error());
        if (!*result || *result>output.size()-copied)
            return ii::core::fail(ErrorCode::failed,"Document media returned a truncated range");
        copied+=*result;
    }
    return {};
}
std::int64_t timestamp(const std::array<std::uint8_t,8> &bytes) {
    std::uint64_t bits=0;for (unsigned i=0;i<8;++i) bits|=std::uint64_t(bytes[i])<<(i*8);
    return std::bit_cast<std::int64_t>(bits);
}
#endif
}

DocumentMediaRead documentMediaRead(std::shared_ptr<iiSharedCanvas::DocumentMediaReader> reader) {
    if (!reader) return {};
    return [reader=std::move(reader)](std::string_view id,std::uint64_t offset,std::span<std::uint8_t> output)
        ->ii::core::Result<std::size_t> {
        auto result=(*reader)(id,offset,output);
        if (!result.ok()) return ii::core::fail(ErrorCode::failed,result.result.message);
        return result.bytes;
    };
}

iiSharedCanvas::AsyncVideoResolution resolveDocumentVideo(const iiSharedCanvas::Document &document,
    iiSharedCanvas::FrameIndex position,const DocumentMediaRead &read,const std::function<bool()> &cancelled) {
    using namespace iiSharedCanvas;
    AsyncVideoResolution result;
#if DREAMSCAPES_DOCUMENT_VIDEO
    try {
        for (const auto &layer:document.layers) {
            const auto *videoLayer=std::get_if<VideoLayer>(&layer);
            const auto *source=videoLayer ? std::get_if<StaticSource>(&videoLayer->source) : nullptr;
            const auto *asset=source ? findVideoAsset(document,source->assetId) : nullptr;
            if (!asset || !asset->encoded) continue;
            const auto index=videoFrameIndexAt(document,*videoLayer,position);
            if (!index || videoFrameOverrideAt(document,*videoLayer,position)) continue;
            if (!read) {result.error="Document video media access is unavailable";return result;}
            if (cancelled && cancelled()) {result.error="Video frame resolution was canceled";return result;}
            std::array<std::uint8_t,8> ptsBytes{};
            auto loaded=exact(read,asset->encoded->timestampIndexMediaId,std::uint64_t(*index)*8,ptsBytes);
            if (!loaded) {result.error=loaded.error().message;return result;}
            const auto pts=timestamp(ptsBytes);
            auto decoded=video::decode_frame_covering_pts(stream(read,asset->encoded->mediaId,asset->encoded->byteLength),
                                                          pts,{},cancelled);
            if (!decoded) {result.error=decoded.error().message;return result;}
            auto &image=decoded->frame.image;
            const auto extent=asset->encoded->extent;
            const auto pixels=std::uint64_t(extent.width)*extent.height;
            if (decoded->frame.pts!=pts || decoded->frame_display_matrix_differs ||
                image.width!=static_cast<std::uint32_t>(extent.width) || image.height!=static_cast<std::uint32_t>(extent.height) ||
                image.rgba.size()!=pixels*4) {result.error="Document video frame does not match its stored index";return result;}
            auto raster=makeRasterLayer(extent.width,extent.height,0);
            for (std::size_t i=0;i<raster.pixels.size();++i) {
                const auto *p=image.rgba.data()+4*i;
                raster.pixels[i]=(std::uint32_t(p[3])<<24)|(std::uint32_t(p[0])<<16)|(std::uint32_t(p[1])<<8)|p[2];
            }
            result.frames.push_back({asset->id,layerProperties(layer).id,*index,std::move(raster)});
        }
    } catch (const std::exception &error) {result.frames.clear();result.error=error.what();}
      catch (...) {result.frames.clear();result.error="Cannot resolve document video";}
#else
    (void)position;(void)read;(void)cancelled;
    if (std::ranges::any_of(document.assets,[](const Asset &asset) {
        const auto *value=std::get_if<VideoAsset>(&asset);return value && value->encoded.has_value();
    })) result.error="Document video decoding is unavailable in this build";
#endif
    return result;
}

ii::core::Result<void> readDocumentAudio(const iiSharedCanvas::AudioAsset &asset,std::uint64_t first,
    std::span<float> output,const DocumentMediaRead &read,const std::function<bool()> &cancelled) {
    if (!asset.encoded || !read || !asset.channelCount || output.size()%asset.channelCount)
        return ii::core::fail(ErrorCode::invalid_argument,"Invalid encoded audio request");
    const auto &source=*asset.encoded;auto count=output.size()/asset.channelCount;
    if (first>source.sampleFrames || count>source.sampleFrames-first || !source.timeBase.numerator ||
        !source.timeBase.denominator || !asset.sampleRate || !source.sourceFrames ||
        source.sourceOffset>source.sourceFrames || source.leadingSilence>source.sampleFrames)
        return ii::core::fail(ErrorCode::out_of_range,"Encoded audio range is outside the source");
    if (!count) return {};
    if (cancelled && cancelled()) return ii::core::fail(ErrorCode::cancelled,"Audio frame resolution was canceled");
    std::ranges::fill(output,0.0F);
    const auto logicalEnd=first+count;
    const auto available=source.sourceFrames-source.sourceOffset;
    const auto last=available>std::numeric_limits<std::uint64_t>::max()-source.leadingSilence ?
        std::numeric_limits<std::uint64_t>::max() : source.leadingSilence+available;
    const auto firstData=std::max(first,source.leadingSilence),lastData=std::min(logicalEnd,last);
    if (firstData>=lastData) return {};
    const auto outputOffset=static_cast<std::size_t>(firstData-first)*asset.channelCount;
    const auto outputCount=static_cast<std::size_t>(lastData-firstData)*asset.channelCount;
    output=output.subspan(outputOffset,outputCount);
    first=source.sourceOffset+(firstData-source.leadingSilence);
    count=output.size()/asset.channelCount;
#if DREAMSCAPES_DOCUMENT_VIDEO
    try {
        std::uint64_t ticks=0;std::int64_t start=0;
        if (!multiplyDivide(first,source.timeBase.denominator,
                std::uint64_t(source.timeBase.numerator)*asset.sampleRate,false,ticks) ||
            !addTicks(source.firstPts,ticks,start))
            return ii::core::fail(ErrorCode::out_of_range,"Audio seek time is unrepresentable");
        const auto end=first+count;std::uint64_t last=0;bool saw=false;
        auto decoded=video::decode_audio_stream(stream(read,source.mediaId,source.byteLength),source.streamIndex,
            [&](const video::AudioStreamInfo &info,const video::AudioChunk &chunk)->image::Result<bool> {
                if (info.sample_rate!=asset.sampleRate || info.channels!=asset.channelCount ||
                    info.time_base.numerator!=source.timeBase.numerator || info.time_base.denominator!=source.timeBase.denominator ||
                    chunk.samples.size()%asset.channelCount)
                    return std::unexpected(image::Error{image::ErrorCode::invalid_input,"Audio stream metadata changed"});
                const bool negative=chunk.pts<source.firstPts;
                const auto relative=negative ? std::uint64_t(source.firstPts)-std::uint64_t(chunk.pts) :
                    std::uint64_t(chunk.pts)-std::uint64_t(source.firstPts);
                std::uint64_t rounded=0;
                if (!multiplyDivide(relative,std::uint64_t(source.timeBase.numerator)*asset.sampleRate,
                                    source.timeBase.denominator,true,rounded))
                    return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Audio timestamp is unrepresentable"});
                const auto length=std::uint64_t(chunk.samples.size()/asset.channelCount);
                const auto skip=negative ? std::min(rounded,length) : 0;
                auto begin=negative ? std::uint64_t{0} : rounded;
                if (skip==length) return true;
                // A container timestamp may be coarser than one sample.
                // Preserve a contiguous decoded stream when the discrepancy is
                // within one timestamp tick; larger gaps remain silent.
                const auto scale=std::uint64_t(source.timeBase.numerator)*asset.sampleRate;
                const auto tolerance=scale/source.timeBase.denominator+(scale%source.timeBase.denominator!=0);
                if (saw && (begin>=last ? begin-last : last-begin)<=tolerance) begin=last;
                if (length-skip>std::numeric_limits<std::uint64_t>::max()-begin)
                    return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Audio sample range is unrepresentable"});
                const auto finish=begin+length-skip;
                if (saw && begin<last)
                    return std::unexpected(image::Error{image::ErrorCode::invalid_input,"Audio timestamps overlap"});
                saw=true;last=finish;
                const auto copyFirst=std::max(first,begin),copyEnd=std::min(end,finish);
                if (copyFirst<copyEnd) {
                    const auto input=static_cast<std::size_t>(skip+copyFirst-begin)*asset.channelCount;
                    const auto destination=static_cast<std::size_t>(copyFirst-first)*asset.channelCount;
                    std::copy_n(chunk.samples.begin()+input,(copyEnd-copyFirst)*asset.channelCount,output.begin()+destination);
                }
                return finish<end;
            },start,512ULL*1024*1024,cancelled);
        if (!decoded) return ii::core::fail(decoded.error().code==image::ErrorCode::cancelled ? ErrorCode::cancelled :
            ErrorCode::failed,decoded.error().message);
        if (!saw || (decoded->complete && last<end))
            return ii::core::fail(ErrorCode::failed,"Audio stream ended before its stored length");
        return {};
    } catch (const std::exception &error) {return ii::core::fail(ErrorCode::failed,error.what());}
      catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot resolve document audio");}
#else
    (void)cancelled;
    return ii::core::fail(ErrorCode::unsupported,"Document audio decoding is unavailable in this build");
#endif
}
}
