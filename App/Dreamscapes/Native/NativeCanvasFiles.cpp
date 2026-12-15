#include "NativeCanvasFiles.h"
#include <File/DocumentFile.h>
#include <Media/MediaIo.h>
#include <Render/FrameRenderer.h>
#include <iiFileProvider>
#include <FileCatalog.h>
#include <iiFileProviderNative.h>
#include <iiVisualCodec/ImageCodec.h>
#if DREAMSCAPES_VIDEO_IMPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <exception>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <utility>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
using iiSharedCanvas::DocumentFile;
using iiSharedCanvas::DocumentFileCode;
std::string utf8(const std::filesystem::path &path) {
    const auto text=path.u8string(); return {text.begin(),text.end()};
}
std::string extension(const std::filesystem::path &path) {
    auto suffix=path.extension().string();
    std::ranges::transform(suffix,suffix.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    return suffix;
}
bool validPath(const std::filesystem::path &path) {
    if (!path.is_absolute() || path.filename().empty() || path.lexically_normal()!=path) return false;
    return true;
}
bool valid(const std::filesystem::path &path) {return validPath(path) && extension(path)==".iisc";}
// Imported media becomes a self-contained new document. Its transparent board
// preserves image alpha and owns the subsequently inserted media layer.
void addImportedArtboard(iiSharedCanvas::Document &document,const std::filesystem::path &path) {
    auto name=utf8(path.stem());
    if (name.empty()) name=utf8(path.filename());
    document.artboards.push_back(iiSharedCanvas::Artboard{"artboard.imported",std::move(name),
        {{0,0},document.extent},0x00000000U,true});
}
ii::core::ErrorCode errorCode(DocumentFileCode code) {
    switch (code) {
    case DocumentFileCode::AlreadyExists:return ErrorCode::already_exists;
    case DocumentFileCode::InvalidArgument:
    case DocumentFileCode::InvalidPath:
    case DocumentFileCode::InvalidDocument:return ErrorCode::invalid_argument;
    case DocumentFileCode::LimitExceeded:return ErrorCode::out_of_range;
    case DocumentFileCode::UnsupportedFormat:return ErrorCode::unsupported;
    case DocumentFileCode::Conflict:return ErrorCode::busy;
    default:return ErrorCode::failed;
    }
}
template<class T> ii::core::Result<T> failure(const iiSharedCanvas::DocumentFileResult &result) {
    return ii::core::fail(errorCode(result.code),result.message.empty()?"Canvas file operation failed":result.message);
}
// The provider's object identity includes ctime, which legitimately changes
// when Society or the native preview worker publishes extended attributes.
// Keep the physical file identity and data modification time separate from a
// streaming content digest so metadata changes cannot hide real file changes.
CanvasContentIdentity contentMetadata(const std::filesystem::path &path) {
    (void)iiFileProvider::ObjectSource::inspect(path); // rejects redirected paths
    CanvasContentIdentity value;
#if defined(_WIN32)
    const auto handle=::CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (handle==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot inspect canvas identity");
    BY_HANDLE_FILE_INFORMATION info{};
    const bool ok=::GetFileInformationByHandle(handle,&info)!=0;
    ::CloseHandle(handle);
    if (!ok || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))
        throw std::runtime_error("Invalid canvas identity");
    value.device=info.dwVolumeSerialNumber;
    value.object=(std::uint64_t(info.nFileIndexHigh)<<32)|info.nFileIndexLow;
    value.size=(std::uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
    const auto ticks=(std::uint64_t(info.ftLastWriteTime.dwHighDateTime)<<32)|info.ftLastWriteTime.dwLowDateTime;
    value.modifiedSeconds=static_cast<std::int64_t>(ticks/10000000ULL);
    value.modifiedNanoseconds=static_cast<std::int64_t>((ticks%10000000ULL)*100ULL);
#else
    struct stat info{};
    if (::lstat(path.c_str(),&info)!=0 || !S_ISREG(info.st_mode) || info.st_size<0)
        throw std::runtime_error("Cannot inspect canvas identity");
    value.device=static_cast<std::uint64_t>(info.st_dev);
    value.object=static_cast<std::uint64_t>(info.st_ino);
    value.size=static_cast<std::uint64_t>(info.st_size);
#if defined(__APPLE__)
    value.modifiedSeconds=info.st_mtimespec.tv_sec; value.modifiedNanoseconds=info.st_mtimespec.tv_nsec;
#else
    value.modifiedSeconds=info.st_mtim.tv_sec; value.modifiedNanoseconds=info.st_mtim.tv_nsec;
#endif
#endif
    return value;
}
CanvasContentIdentity contentIdentity(const std::filesystem::path &path) {
    auto before=contentMetadata(path);
    std::ifstream input(path,std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read canvas content");
    std::vector<char> bytes(iiFileProvider::FileCatalog::maximumChunk);
    // Hash fixed-size chunks into a bounded hash chain: no document-sized
    // allocation, and the order and final partial chunk remain significant.
    std::string digest=iiFileProvider::native::sha256("Dreamscapes canvas content v1");
    std::uint64_t total=0;
    while (input) {
        input.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        const auto count=input.gcount();
        if (count>0) {
            total+=static_cast<std::uint64_t>(count);
            digest=iiFileProvider::native::sha256(digest+iiFileProvider::native::sha256(
                std::string_view(bytes.data(),static_cast<std::size_t>(count))));
        }
    }
    if (!input.eof() || total!=before.size || contentMetadata(path)!=before)
        throw std::runtime_error("Canvas content changed while it was read");
    before.digest=std::move(digest);
    return before;
}
ii::core::Result<CanvasFileVersion> currentVersion(const std::filesystem::path &path,
                                                   std::optional<std::uint64_t> expected={}) {
    try {
        iiSharedCanvas::DocumentFileInfo info;
        const auto status=DocumentFile::readStorageInfo(utf8(path),info);
        if (!status.ok()) return failure<CanvasFileVersion>(status);
        const auto content=info.storageVersion>=3 ? contentMetadata(path) : contentIdentity(path);
        const auto after=iiFileProvider::ObjectSource::inspect(path);
        auto afterContent=contentMetadata(path);afterContent.digest=content.digest;
        if (content!=afterContent || (expected && info.revision!=*expected))
            return ii::core::fail(ErrorCode::busy,"Canvas changed while its saved version was checked");
        return CanvasFileVersion{path,after,info.revision,true,content,info.storageVersion};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot inspect the canvas file",std::current_exception());}
}
ii::core::Result<std::vector<iiSharedCanvas::DocumentMediaInput>> mediaInputs(
    const iiSharedCanvas::Document &document,const DocumentMediaRead &media) {
    std::map<std::string,std::uint64_t,std::less<>> lengths;
    auto add=[&](const std::string &id,std::uint64_t size) {
        const auto [it,inserted]=lengths.emplace(id,size);return inserted || it->second==size;
    };
    for (const auto &asset:document.assets) if (const auto *video=std::get_if<iiSharedCanvas::VideoAsset>(&asset);video && video->encoded) {
        if (!add(video->encoded->mediaId,video->encoded->byteLength) ||
            !add(video->encoded->timestampIndexMediaId,std::uint64_t(video->encoded->frameCount)*8))
            return ii::core::fail(ErrorCode::invalid_argument,"Document media lengths disagree");
    }
    for (const auto &audio:document.audioAssets) if (audio.encoded && !add(audio.encoded->mediaId,audio.encoded->byteLength))
        return ii::core::fail(ErrorCode::invalid_argument,"Document media lengths disagree");
    if (!lengths.empty() && !media) return ii::core::fail(ErrorCode::invalid_argument,"Document media access is unavailable");
    std::vector<iiSharedCanvas::DocumentMediaInput> inputs;inputs.reserve(lengths.size());
    for (const auto &[id,size]:lengths) inputs.push_back({id,size,[media,id](std::uint64_t offset,std::span<std::uint8_t> output) {
        auto result=media(id,offset,output);
        if (!result) return iiSharedCanvas::DocumentMediaReadResult{0,{DocumentFileCode::IoError,false,result.error().message}};
        return iiSharedCanvas::DocumentMediaReadResult{*result,{}};
    }});
    return inputs;
}
ii::core::Result<DocumentMediaRead> savedMedia(const std::filesystem::path &path,
    const std::vector<iiSharedCanvas::DocumentMediaInput> &inputs,DocumentMediaRead prior) {
    if (inputs.empty()) return prior;
    iiSharedCanvas::Document snapshot;std::shared_ptr<iiSharedCanvas::DocumentMediaReader> reader;
    auto opened=DocumentFile::readSnapshotWithMedia(utf8(path),snapshot,reader);
    if (!opened.ok()) return failure<DocumentMediaRead>(opened);
    if (!reader) return ii::core::fail(ErrorCode::failed,"Saved document has no media reader");
    std::set<std::string,std::less<>> ids;for (const auto &input:inputs) ids.insert(input.id);
    auto next=documentMediaRead(std::move(reader));
    return DocumentMediaRead([next=std::move(next),prior=std::move(prior),ids=std::move(ids)](
        std::string_view id,std::uint64_t offset,std::span<std::uint8_t> output)->ii::core::Result<std::size_t> {
        if (ids.contains(id)) return next(id,offset,output);
        if (prior) return prior(id,offset,output);
        return ii::core::fail(ErrorCode::invalid_argument,"Document media is unavailable");
    });
}
}
bool isCanvasImage(const std::filesystem::path &path) {
    if (!validPath(path)) return false;
    const auto suffix=extension(path);
    return suffix==".png" || suffix==".jpg" || suffix==".jpeg" || suffix==".bmp" ||
        suffix==".webp" || suffix==".tif" || suffix==".tiff" || suffix==".tga";
}
bool isCanvasVideo(const std::filesystem::path &path) {
    if (!validPath(path)) return false;
    const auto suffix=extension(path);
    return suffix==".mp4" || suffix==".mov" || suffix==".mkv" || suffix==".avi";
}
bool videoImportAvailable() noexcept {
#if DREAMSCAPES_VIDEO_IMPORT
    try {return !ii::visual::video::backend_info().version.empty();} catch (...) {return false;}
#else
    return false;
#endif
}
ii::core::Result<void> validateCanvasVideoBudget(std::uint32_t width,std::uint32_t height,std::uint32_t frames) {
    const iiSharedCanvas::MediaLimits bounds;
    const auto pixels=std::uint64_t(width)*height;
    if (!pixels || !frames || pixels>bounds.maxPixelsPerFrame || pixels>bounds.maxDecodedBytes/4)
        return ii::core::fail(ErrorCode::out_of_range,
            "A video frame exceeds the editor memory or dimension limit");
    return {};
}
ii::core::Result<CanvasFileResult> importCanvasVideo(const std::filesystem::path &path,std::stop_token stop,
    const std::filesystem::path &stagingRoot) {
    if (!isCanvasVideo(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute supported video file path");
#if DREAMSCAPES_VIDEO_IMPORT
    try {
        if (!stagingRoot.is_absolute() || !std::filesystem::is_directory(stagingRoot))
            return ii::core::fail(ErrorCode::invalid_argument,"A private video staging directory is required");
        struct Lease final {
            explicit Lease(const std::filesystem::path &root):directory(root) {}
            iiFileProvider::native::TemporaryDirectory directory;
            std::shared_ptr<iiSharedCanvas::DocumentMediaReader> reader;
        };
        auto lease=std::make_shared<Lease>(stagingRoot);
        if (!lease->directory.isValid()) return ii::core::fail(ErrorCode::failed,"Cannot create video staging storage");
        const auto identity=iiFileProvider::ObjectSource::inspect(path);
        const iiSharedCanvas::MediaLimits bounds;
        ii::visual::video::Limits limits;
        limits.decoded_bytes=static_cast<std::size_t>(bounds.maxDecodedBytes);
        limits.image.pixel_bytes=static_cast<std::size_t>(std::min(bounds.maxDecodedBytes,bounds.maxPixelsPerFrame*4));
        auto inputFile=iiFileProvider::native::File::openRead(path);
        if (!inputFile || inputFile->size()!=identity.size)
            return ii::core::fail(ErrorCode::busy,"Video changed while it was being opened");
        namespace video=ii::visual::video;
        namespace image=ii::visual::image;
        video::StreamInput input{identity.size,[&](std::uint64_t offset,std::span<std::uint8_t> output)->image::Result<std::size_t> {
            if (stop.stop_requested()) return std::unexpected(image::Error{image::ErrorCode::cancelled,"Video import canceled"});
            if (!inputFile->seek(offset)) return std::unexpected(image::Error{image::ErrorCode::codec_failure,"Cannot seek video input"});
            const auto count=inputFile->read(reinterpret_cast<char*>(output.data()),static_cast<std::int64_t>(output.size()));
            if (count<=0) return std::unexpected(image::Error{image::ErrorCode::codec_failure,"Cannot read video input"});
            return static_cast<std::size_t>(count);
        }};
        const auto codecFailure=[](const auto &error) {
            const auto code=error.code==ii::visual::image::ErrorCode::limit_exceeded?ErrorCode::out_of_range:
                error.code==ii::visual::image::ErrorCode::unsupported_format?ErrorCode::unsupported:
                error.code==ii::visual::image::ErrorCode::cancelled?ErrorCode::cancelled:ErrorCode::failed;
            return ii::core::fail(code,error.message.empty()?"Cannot decode the video":error.message);
        };
        const auto inspected=video::inspect_stream(input,limits,[stop]{return stop.stop_requested();});
        if (!inspected) return codecFailure(inspected.error());
        const auto &streams=inspected->streams;const auto &display=inspected->display;
        if (streams.video!=1 || streams.subtitle || streams.attachment || streams.data || streams.other ||
            inspected->audio_indices.size()!=streams.audio)
            return ii::core::fail(ErrorCode::unsupported,"Video contains additional streams that cannot be retained");
        const std::array<std::int32_t,9> identityMatrix{65536,0,0,0,65536,0,0,0,1073741824};
        const auto ratio=display.sample_aspect_ratio;
        if ((ratio.numerator && ratio.numerator!=ratio.denominator) ||
            (display.has_display_matrix && display.display_matrix!=identityMatrix) ||
            (!display.rotation_tag.empty() && display.rotation_tag!="0") ||
            display.video.spatial.projection!=ii::visual::spatial::Projection::rectilinear ||
            display.video.spatial.stereo!=ii::visual::spatial::StereoLayout::mono ||
            display.video.spatial.pose.translation!=std::array<double,3>{0,0,0} ||
            display.video.spatial.pose.rotation!=std::array<double,4>{0,0,0,1})
            return ii::core::fail(ErrorCode::unsupported,"Video pixel aspect ratio or display transform cannot be retained");
        const auto rate=display.video.frame_rate,base=display.video.time_base;
        if (rate.numerator<=0 || rate.denominator<=0 || base.numerator<=0 || base.denominator<=0 ||
            display.video.width>std::numeric_limits<std::int32_t>::max() || display.video.height>std::numeric_limits<std::int32_t>::max())
            return ii::core::fail(ErrorCode::unsupported,"Video timing or display metadata cannot be retained");
        if (auto budget=validateCanvasVideoBudget(display.video.width,display.video.height,1);!budget) return std::unexpected(budget.error());
        const auto indexPath=lease->directory.path()/"timestamps.bin";
        std::ofstream indexOutput(indexPath,std::ios::binary|std::ios::trunc);
        if (!indexOutput) return ii::core::fail(ErrorCode::failed,"Cannot create video timestamp index");
        const long double tickStep=(static_cast<long double>(rate.denominator)*base.denominator)/
            (static_cast<long double>(rate.numerator)*base.numerator);
        std::int64_t first=0;std::uint64_t frameCount=0;
        auto scan=video::decode_stream(input,[&](std::uint64_t i,const video::Frame &frame)->image::Result<bool> {
            if (!i) first=frame.pts;
            if (i>=std::numeric_limits<iiSharedCanvas::FrameIndex>::max())
                return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Video exceeds the document frame-number representation"});
            // Presentation timestamps determine frame transitions. Some
            // muxers report a packet duration that overlaps the next PTS;
            // rejecting that duration would reject our own AAC MP4 output.
            if (frame.image.width!=display.video.width || frame.image.height!=display.video.height ||
                std::fabs(static_cast<long double>(frame.pts)-static_cast<long double>(first)-static_cast<long double>(i)*tickStep)>1.0L)
                return std::unexpected(image::Error{image::ErrorCode::unsupported_format,
                    "Variable-rate or resized video cannot be retained at frame "+std::to_string(i)+
                    " (PTS "+std::to_string(frame.pts)+", duration "+std::to_string(frame.duration)+
                    ", expected step "+std::to_string(static_cast<double>(tickStep))+")"});
            auto bits=std::bit_cast<std::uint64_t>(frame.pts);std::array<char,8> bytes{};
            for (unsigned j=0;j<8;++j) bytes[j]=static_cast<char>((bits>>(8*j))&255);
            indexOutput.write(bytes.data(),bytes.size());
            if (!indexOutput) return std::unexpected(image::Error{image::ErrorCode::codec_failure,"Cannot write video timestamp index"});
            ++frameCount;return true;
        },limits,[stop]{return stop.stop_requested();});
        indexOutput.close();
        if (!scan) return codecFailure(scan.error());
        if (!scan->complete || scan->frame_display_matrix_differs || !frameCount || !indexOutput)
            return ii::core::fail(ErrorCode::unsupported,"Video timing, frame metadata or timestamp index is invalid");
        const auto mediaId="video."+utf8(lease->directory.path().filename());
        const auto indexId=mediaId+".timestamps";
        iiSharedCanvas::Document document;
        document.extent={static_cast<std::int32_t>(display.video.width),static_cast<std::int32_t>(display.video.height)};
        addImportedArtboard(document,path);
        document.timeline.frameRate={static_cast<std::uint32_t>(rate.numerator),static_cast<std::uint32_t>(rate.denominator)};
        document.timeline.frameCount=static_cast<iiSharedCanvas::FrameIndex>(frameCount);
        iiSharedCanvas::VideoAsset asset{"video",document.timeline.frameRate,{}};
        asset.encoded=iiSharedCanvas::EncodedVideoSource{mediaId,document.extent,static_cast<iiSharedCanvas::FrameIndex>(frameCount),
            {static_cast<std::uint32_t>(base.numerator),static_cast<std::uint32_t>(base.denominator)},first,identity.size,indexId};
        document.assets.emplace_back(std::move(asset));
        iiSharedCanvas::LayerProperties properties{"video.layer",utf8(path.filename())};
        properties.artboardId=document.artboards.front().id;
        document.layers.emplace_back(iiSharedCanvas::VideoLayer{std::move(properties),iiSharedCanvas::StaticSource{"video"},{}});
        for (std::size_t track=0;track<inspected->audio_indices.size();++track) {
            std::optional<video::AudioStreamInfo> audioInfo;std::int64_t audioFirst=0;
            std::uint64_t sourceFrames=0;
            auto audio=video::decode_audio_stream(input,inspected->audio_indices[track],
                [&](const video::AudioStreamInfo &info,const video::AudioChunk &chunk)->image::Result<bool> {
                    if (!audioInfo) {audioInfo=info;audioFirst=chunk.pts;}
                    if (!info.sample_rate || !info.channels || info.channels>2 || info.time_base.numerator<=0 ||
                        info.time_base.denominator<=0 || chunk.samples.size()%info.channels)
                        return std::unexpected(image::Error{image::ErrorCode::unsupported_format,"Video audio format is unsupported"});
                    const auto position=(static_cast<long double>(chunk.pts)-static_cast<long double>(audioFirst))*
                        info.time_base.numerator*info.sample_rate/info.time_base.denominator;
                    if (!std::isfinite(position) || position<0 || position>static_cast<long double>(std::numeric_limits<std::uint64_t>::max()))
                        return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Video audio timestamp is unrepresentable"});
                    auto begin=static_cast<std::uint64_t>(std::floor(position+0.5L));
                    const auto tolerance=std::uint64_t(std::ceil(static_cast<long double>(info.time_base.numerator)*info.sample_rate/info.time_base.denominator));
                    if ((begin>=sourceFrames?begin-sourceFrames:sourceFrames-begin)<=tolerance) begin=sourceFrames;
                    if (begin<sourceFrames || chunk.samples.size()/info.channels>std::numeric_limits<std::uint64_t>::max()-begin)
                        return std::unexpected(image::Error{image::ErrorCode::unsupported_format,"Video audio timestamps overlap or overflow"});
                    sourceFrames=begin+chunk.samples.size()/info.channels;return true;
                },std::nullopt,static_cast<std::size_t>(bounds.maxDecodedBytes),[stop]{return stop.stop_requested();});
            if (!audio) return codecFailure(audio.error());
            if (!audio->complete || !audioInfo || !sourceFrames)
                return ii::core::fail(ErrorCode::unsupported,"Video audio has no usable samples");
            const auto logical=iiSharedCanvas::audioSampleFrameCount(document.timeline.frameCount,document.timeline.frameRate,audioInfo->sample_rate);
            if (!logical || !*logical) return ii::core::fail(ErrorCode::out_of_range,"Video audio duration is unrepresentable");
            const auto offset=(static_cast<long double>(audioFirst)*audioInfo->time_base.numerator/audioInfo->time_base.denominator-
                static_cast<long double>(first)*base.numerator/base.denominator)*audioInfo->sample_rate;
            if (!std::isfinite(offset) || std::fabs(offset)>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
                return ii::core::fail(ErrorCode::out_of_range,"Video audio offset is unrepresentable");
            const auto offsetSamples=static_cast<std::int64_t>(std::llround(offset));
            const auto leading=offsetSamples>0 ? std::min<std::uint64_t>(offsetSamples,*logical) : 0;
            const auto trim=offsetSamples<0 ? std::min<std::uint64_t>(std::uint64_t{0}-std::uint64_t(offsetSamples),sourceFrames) : 0;
            const auto number=std::to_string(track+1);iiSharedCanvas::AudioAsset sound{"audio."+number,audioInfo->sample_rate,
                static_cast<std::uint16_t>(audioInfo->channels),{}};
            sound.encoded=iiSharedCanvas::EncodedAudioSource{mediaId,identity.size,inspected->audio_indices[track],*logical,
                {static_cast<std::uint32_t>(audioInfo->time_base.numerator),static_cast<std::uint32_t>(audioInfo->time_base.denominator)},
                audioFirst,sourceFrames,leading,trim};
            document.audioAssets.push_back(std::move(sound));
            document.audioTracks.push_back(iiSharedCanvas::AudioTrackLayer{"track."+number,"Audio "+number,false,0,
                {iiSharedCanvas::AudioClip{"clip."+number,"Audio "+number,"audio."+number,0,document.timeline.frameCount,0,0,true}}});
        }
        if (iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Video changed while it was being opened");
        auto timestamps=iiFileProvider::native::File::openRead(indexPath);
        auto readFile=[stop](iiFileProvider::native::ReadFile &file,std::uint64_t offset,std::span<std::uint8_t> out) {
            if (stop.stop_requested()) return iiSharedCanvas::DocumentMediaReadResult{0,{DocumentFileCode::IoError,false,"Video import canceled"}};
            if (!file.seek(offset)) return iiSharedCanvas::DocumentMediaReadResult{0,{DocumentFileCode::IoError,false,"Cannot seek video media"}};
            const auto size=file.read(reinterpret_cast<char*>(out.data()),static_cast<std::int64_t>(out.size()));
            if (size<=0) return iiSharedCanvas::DocumentMediaReadResult{0,{DocumentFileCode::IoError,false,"Cannot read video media"}};
            return iiSharedCanvas::DocumentMediaReadResult{static_cast<std::size_t>(size),{}};
        };
        std::array<iiSharedCanvas::DocumentMediaInput,2> inputs{{
            {mediaId,identity.size,[&](auto offset,auto output){return readFile(*inputFile,offset,output);}},
            {indexId,frameCount*8,[&](auto offset,auto output){return readFile(*timestamps,offset,output);}}}};
        const auto staged=lease->directory.path()/"media.iisc";DocumentFile owner;
        const auto created=owner.createWithMedia(utf8(staged),document,inputs);
        if (!created.ok()) return failure<CanvasFileResult>(created);
        owner.close();
        if (iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Video changed while it was being copied");
        iiSharedCanvas::Document confirmed;
        const auto opened=DocumentFile::readSnapshotWithMedia(utf8(staged),confirmed,lease->reader);
        if (!opened.ok()) return failure<CanvasFileResult>(opened);
        auto access=documentMediaRead(lease->reader);
        DocumentMediaRead retained=[lease,access=std::move(access)](std::string_view id,std::uint64_t offset,std::span<std::uint8_t> output) {
            return access(id,offset,output);
        };
        return CanvasFileResult{std::move(confirmed),CanvasFileVersion{path,identity,0,false},{},std::move(retained)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the video file",std::current_exception());}
#else
    (void)stop;(void)stagingRoot;
    return ii::core::fail(ErrorCode::unsupported,"Video import is disabled in this build");
#endif
}
bool supportsCanvasInput(const std::filesystem::path &path) {return valid(path) || isCanvasImage(path) || isCanvasVideo(path);}
ii::core::Result<CanvasFileResult> importCanvasImage(const std::filesystem::path &path) {
    if (!isCanvasImage(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute supported image file path");
    try {
        const auto identity=iiFileProvider::ObjectSource::inspect(path);
        const iiSharedCanvas::MediaLimits bounds;
        ii::visual::image::Limits limits;
        limits.input_bytes=static_cast<std::size_t>(bounds.maxInputBytes);
        limits.pixel_bytes=static_cast<std::size_t>(std::min(bounds.maxDecodedBytes,bounds.maxPixelsPerFrame*4));
        const auto bytes=iiFileProvider::native::File::read(path,limits.input_bytes);
        const auto input=std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size());
        auto source=ii::visual::image::decode(input,limits);
        if (source && !source->metadata.icc_profile.empty()) source=ii::visual::image::to_srgb(std::move(*source),limits);
        if (!source) {
            const auto code=source.error().code==ii::visual::image::ErrorCode::limit_exceeded?ErrorCode::out_of_range:
                source.error().code==ii::visual::image::ErrorCode::unsupported_format?ErrorCode::unsupported:ErrorCode::failed;
            return ii::core::fail(code,source.error().message.empty()?"Cannot decode the image":source.error().message);
        }
        const auto pixelCount=std::uint64_t(source->width)*source->height;
        if (!source->width || !source->height || source->width>limits.dimension || source->height>limits.dimension ||
            pixelCount>bounds.maxPixelsPerFrame || source->rgba.size()!=pixelCount*4)
            return ii::core::fail(ErrorCode::invalid_argument,"Image decoder returned invalid pixels");
        if (iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Image changed while it was being opened");
        iiSharedCanvas::Document document;
        document.extent={static_cast<std::int32_t>(source->width),static_cast<std::int32_t>(source->height)};
        addImportedArtboard(document,path);
        const auto fps=document.timeline.frameRate;
        if (!fps.numerator || !fps.denominator) return ii::core::fail(ErrorCode::invalid_argument,"The default frame rate is invalid");
        document.timeline.frameCount=static_cast<iiSharedCanvas::FrameIndex>(
            (std::uint64_t(fps.numerator)+fps.denominator-1)/fps.denominator);
        RasterLayer pixels=makeRasterLayer(document.extent.width,document.extent.height,0);
        for (std::size_t i=0;i<pixels.pixels.size();++i) {
            const auto *rgba=source->rgba.data()+4*i;
            pixels.pixels[i]=(std::uint32_t(rgba[3])<<24)|(std::uint32_t(rgba[0])<<16)|
                (std::uint32_t(rgba[1])<<8)|rgba[2];
        }
        document.assets.emplace_back(iiSharedCanvas::RasterAsset{"image",std::move(pixels)});
        iiSharedCanvas::LayerProperties properties{"image.layer",utf8(path.filename())};
        properties.artboardId=document.artboards.front().id;
        document.layers.emplace_back(iiSharedCanvas::StaticBitmapLayer{std::move(properties),iiSharedCanvas::StaticSource{"image"}});
        const std::string warning=source->metadata.dots_per_meter_x || source->metadata.dots_per_meter_y?
            "Print resolution is not retained by the canvas pixel model":std::string{};
        return CanvasFileResult{std::move(document),CanvasFileVersion{path,identity,0,false},std::move(warning)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the image file",std::current_exception());}
}
ii::core::Result<CanvasFileResult> openCanvasFile(const std::filesystem::path &path) {
    if (!valid(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute .iisc file path");
    try {
        const auto identity=iiFileProvider::ObjectSource::inspect(path);
        iiSharedCanvas::DocumentFileInfo before;
        const auto info=DocumentFile::readStorageInfo(utf8(path),before);
        const bool working=info.ok();
        if (!working && info.code!=DocumentFileCode::UnsupportedFormat) return failure<CanvasFileResult>(info);
        const auto content=working?std::optional{before.storageVersion>=3?contentMetadata(path):contentIdentity(path)}:std::nullopt;
        iiSharedCanvas::Document document;
        std::shared_ptr<iiSharedCanvas::DocumentMediaReader> media;
        const auto read=DocumentFile::readSnapshotWithMedia(utf8(path),document,media);
        if (!read.ok()) return failure<CanvasFileResult>(read);
        if (!working && iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Canvas changed while it was being opened");
        if (working) {
            iiSharedCanvas::DocumentFileInfo after;
            const auto checked=DocumentFile::readStorageInfo(utf8(path),after);
            if (!checked.ok()) return failure<CanvasFileResult>(checked);
            auto finalContent=contentMetadata(path);finalContent.digest=content->digest;
            if (before.revision!=after.revision || before.storageVersion!=after.storageVersion ||
                finalContent!=*content)
                return ii::core::fail(ErrorCode::busy,"Canvas changed while it was being opened");
        }
        return CanvasFileResult{std::move(document),CanvasFileVersion{path,iiFileProvider::ObjectSource::inspect(path),working?before.revision:0,working,content,before.storageVersion},{},documentMediaRead(std::move(media))};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the canvas file",std::current_exception());}
}
ii::core::Result<RasterLayer> previewCanvasFile(const std::filesystem::path &path) {
    using namespace iiSharedCanvas;
    try {
        auto opened=openCanvasFile(path);if (!opened) return std::unexpected(opened.error());
        const auto region=documentViewRegion(opened->document);
        if (region.extent.width<=0 || region.extent.height<=0)
            return ii::core::fail(ErrorCode::invalid_argument,"Canvas preview has no valid extent");
        const auto scale=std::min({1.0,512.0/region.extent.width,512.0/region.extent.height});
        const CanvasExtent extent{std::max(1,static_cast<int>(std::floor(region.extent.width*scale))),
                                  std::max(1,static_cast<int>(std::floor(region.extent.height*scale)))};
        auto resolved=resolveDocumentVideo(opened->document,0,opened->media);
        if (!resolved.error.empty()) return ii::core::fail(ErrorCode::failed,resolved.error);
        std::vector<FrameBitmapOverlay> overlays;overlays.reserve(resolved.frames.size());
        for (const auto &frame:resolved.frames)
            overlays.push_back({frame.assetId,{},frame.layerId,FrameResolvedVideo{frame.sourceFrame,&frame.pixels}});
        auto rendered=renderFrameRegion(opened->document,0,region,extent,
            extent==region.extent?RasterSampling::Nearest:RasterSampling::Smooth,overlays);
        if (!rendered.ok()) return ii::core::fail(ErrorCode::failed,rendered.message);
        return std::move(rendered.pixels);
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot render canvas preview",std::current_exception());}
}
ii::core::Result<CanvasFileResult> createCanvasFile(const std::filesystem::path &path,const iiSharedCanvas::Document &document,
    DocumentMediaRead media) {
    if (!valid(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute .iisc file path");
    try {
        DocumentFile file;
        auto inputs=mediaInputs(document,media);if (!inputs) return std::unexpected(inputs.error());
        const auto created=inputs->empty()?file.create(utf8(path),document):file.createWithMedia(utf8(path),document,*inputs);
        if (!created.ok()) return failure<CanvasFileResult>(created);
        const auto revision=file.revision();
        auto saved=*file.document();
        file.close();
        auto version=currentVersion(path,revision);
        if (!version) return ii::core::fail(version.error().code,
            "Canvas was created, but its saved version could not be verified: "+version.error().message,version.error().cause);
        auto access=savedMedia(path,*inputs,std::move(media));
        if (!access) return ii::core::fail(access.error().code,"Canvas was created, but its media could not be verified: "+access.error().message);
        return CanvasFileResult{std::move(saved),std::move(*version),{},std::move(*access)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot create the canvas file",std::current_exception());}
}
ii::core::Result<CanvasFileResult> saveCanvasFile(const CanvasFileVersion &version,const iiSharedCanvas::Document &document,
    DocumentMediaRead media) {
    if (!valid(version.path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute .iisc file path");
    if (!version.working) return ii::core::fail(ErrorCode::unsupported,"Save this packed canvas as a new working file");
    try {
        if (!version.content || (version.storageVersion>=3?contentMetadata(version.path):contentIdentity(version.path))!=*version.content)
            return ii::core::fail(ErrorCode::busy,"Canvas file was replaced or changed; reopen before saving");
        DocumentFile file;
        const auto opened=file.open(utf8(version.path));
        if (!opened.ok()) return failure<CanvasFileResult>(opened);
        auto afterOpen=contentMetadata(version.path);afterOpen.digest=version.content->digest;
        if (file.revision()!=version.revision || afterOpen!=*version.content)
            return ii::core::fail(ErrorCode::busy,"Canvas file changed; reopen before saving");
        auto inputs=mediaInputs(document,media);if (!inputs) return std::unexpected(inputs.error());
        auto existing=mediaInputs(*file.document(),media);if (!existing) return std::unexpected(existing.error());
        // The snapshot reader checks its captured immutable media manifest
        // without reading payload bytes, even if file metadata was preserved.
        for (const auto &item:*existing) {
            auto unchanged=media(item.id,0,{});
            if (!unchanged) return ii::core::fail(ErrorCode::busy,"Canvas media changed; reopen before saving");
        }
        std::set<std::string,std::less<>> known;for (const auto &item:*existing) known.insert(item.id);
        auto added=*inputs;std::erase_if(added,[&](const auto &item){return known.contains(item.id);});
        const auto edit=[&](iiSharedCanvas::Document &draft){draft=document; return true;};
        const auto saved=added.empty()?file.edit(edit):file.editWithMedia(edit,added);
        if (!saved.ok()) return failure<CanvasFileResult>(saved);
        const auto revision=file.revision();
        auto confirmed=*file.document();
        file.close();
        auto current=currentVersion(version.path,revision);
        if (!current) return ii::core::fail(current.error().code,
            "Canvas was saved, but its saved version could not be verified: "+current.error().message,current.error().cause);
        auto access=savedMedia(version.path,*inputs,std::move(media));
        if (!access) return ii::core::fail(access.error().code,"Canvas was saved, but its media could not be verified: "+access.error().message);
        return CanvasFileResult{std::move(confirmed),std::move(*current),{},std::move(*access)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot save the canvas file",std::current_exception());}
}
}
