#include "NativeCanvasFiles.h"
#include <File/DocumentFile.h>
#include <Media/MediaIo.h>
#include <iiFileProvider>
#include <FileCatalog.h>
#include <iiFileProviderNative.h>
#include <iiVisualCodec/ImageCodec.h>
#if DREAMSCAPES_VIDEO_IMPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <exception>
#include <fstream>
#include <optional>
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
        const auto content=contentIdentity(path);
        iiSharedCanvas::DocumentFileInfo info;
        const auto status=DocumentFile::readStorageInfo(utf8(path),info);
        if (!status.ok()) return failure<CanvasFileVersion>(status);
        const auto after=iiFileProvider::ObjectSource::inspect(path);
        auto afterContent=contentMetadata(path);afterContent.digest=content.digest;
        if (content!=afterContent || (expected && info.revision!=*expected))
            return ii::core::fail(ErrorCode::busy,"Canvas changed while its saved version was checked");
        return CanvasFileVersion{path,after,info.revision,true,content};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot inspect the canvas file",std::current_exception());}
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
    if (!pixels || !frames || pixels>bounds.maxPixelsPerFrame || frames>bounds.maxFrames ||
        pixels>bounds.maxDecodedBytes/4 || frames>=bounds.maxDecodedBytes/(pixels*4))
        return ii::core::fail(ErrorCode::out_of_range,
            "Video exceeds the editor memory limit; reduce its dimensions, duration or frame rate");
    return {};
}
ii::core::Result<CanvasFileResult> importCanvasVideo(const std::filesystem::path &path,std::stop_token stop) {
    if (!isCanvasVideo(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute supported video file path");
#if DREAMSCAPES_VIDEO_IMPORT
    try {
        const auto identity=iiFileProvider::ObjectSource::inspect(path);
        const iiSharedCanvas::MediaLimits bounds;
        ii::visual::video::Limits limits;
        limits.input_bytes=static_cast<std::size_t>(bounds.maxInputBytes);
        // The decoder retains the complete sequence. Conversion below releases
        // each source frame immediately, so at most one extra frame coexists
        // with that sequence; its exact peak is checked before conversion.
        limits.decoded_bytes=static_cast<std::size_t>(bounds.maxDecodedBytes);
        limits.image.pixel_bytes=static_cast<std::size_t>(std::min(bounds.maxDecodedBytes/2,bounds.maxPixelsPerFrame*4));
        limits.frames=bounds.maxFrames;
        const auto bytes=iiFileProvider::native::File::read(path,limits.input_bytes);
        const auto input=std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size());
        const auto failure=[](const auto &error) {
            const auto code=error.code==ii::visual::image::ErrorCode::limit_exceeded?ErrorCode::out_of_range:
                error.code==ii::visual::image::ErrorCode::unsupported_format?ErrorCode::unsupported:
                error.code==ii::visual::image::ErrorCode::cancelled?ErrorCode::cancelled:ErrorCode::failed;
            return ii::core::fail(code,error.message.empty()?"Cannot decode the video":error.message);
        };
        const auto streams=ii::visual::video::inspect_streams(input,limits);
        if (!streams) return failure(streams.error());
        if (streams->video!=1 || streams->audio || streams->subtitle || streams->attachment || streams->data || streams->other)
            return ii::core::fail(ErrorCode::unsupported,"Video contains additional streams that cannot be retained");
        auto display=ii::visual::video::inspect_display(input,limits);
        if (!display) return failure(display.error());
        const std::array<std::int32_t,9> identityMatrix{65536,0,0,0,65536,0,0,0,1073741824};
        const auto ratio=display->sample_aspect_ratio;
        if (display->audio_stream_count || (ratio.numerator && ratio.numerator!=ratio.denominator) ||
            (display->has_display_matrix && display->display_matrix!=identityMatrix) ||
            (!display->rotation_tag.empty() && display->rotation_tag!="0") ||
            display->video.spatial.projection!=ii::visual::spatial::Projection::rectilinear ||
            display->video.spatial.stereo!=ii::visual::spatial::StereoLayout::mono ||
            display->video.spatial.pose.translation!=std::array<double,3>{0,0,0} ||
            display->video.spatial.pose.rotation!=std::array<double,4>{0,0,0,1})
            return ii::core::fail(ErrorCode::unsupported,"Video audio, pixel aspect ratio or display transform cannot be retained");
        auto decoded=ii::visual::video::decode_with_timing(input,limits,[stop]{return stop.stop_requested();});
        if (!decoded) return failure(decoded.error());
        auto &video=decoded->video;
        const auto rate=video.info.frame_rate,base=video.info.time_base;
        if (decoded->used_fallback_timestamps || decoded->frame_display_matrix_differs || video.frames.empty() ||
            rate.numerator<=0 || rate.denominator<=0 || base.numerator<=0 || base.denominator<=0)
            return ii::core::fail(ErrorCode::unsupported,"Video timing or display metadata cannot be retained");
        if (video.frames.size()>bounds.maxFrames)
            return ii::core::fail(ErrorCode::out_of_range,"Video frame count exceeds the editor limit");
        if (auto budget=validateCanvasVideoBudget(video.info.width,video.info.height,
                static_cast<std::uint32_t>(video.frames.size()));!budget)
            return std::unexpected(budget.error());
        const long double tickStep=(static_cast<long double>(rate.denominator)*base.denominator)/
            (static_cast<long double>(rate.numerator)*base.numerator);
        const auto first=video.frames.front().pts;
        for (std::size_t i=0;i<video.frames.size();++i) {
            const auto &frame=video.frames[i];
            if (std::fabs(static_cast<long double>(frame.pts)-first-static_cast<long double>(i)*tickStep)>1.0L ||
                (frame.duration>0 && std::fabs(static_cast<long double>(frame.duration)-tickStep)>1.0L))
                return ii::core::fail(ErrorCode::unsupported,"Variable-rate video cannot be retained on this timeline");
        }
        if (iiFileProvider::ObjectSource::inspect(path)!=identity)
            return ii::core::fail(ErrorCode::busy,"Video changed while it was being opened");
        iiSharedCanvas::Document document;
        document.extent={static_cast<std::int32_t>(video.info.width),static_cast<std::int32_t>(video.info.height)};
        addImportedArtboard(document,path);
        document.timeline.frameRate={static_cast<std::uint32_t>(rate.numerator),static_cast<std::uint32_t>(rate.denominator)};
        document.timeline.frameCount=static_cast<iiSharedCanvas::FrameIndex>(video.frames.size());
        iiSharedCanvas::VideoAsset asset{"video",document.timeline.frameRate,{}};
        asset.frames.reserve(video.frames.size());
        for (auto &frame:video.frames) {
            auto &source=frame.image;
            const auto pixels=std::uint64_t(source.width)*source.height;
            if (source.width!=video.info.width || source.height!=video.info.height || !pixels ||
                pixels>bounds.maxPixelsPerFrame || source.rgba.size()!=pixels*4)
                return ii::core::fail(ErrorCode::invalid_argument,"Video decoder returned invalid pixels");
            auto raster=makeRasterLayer(document.extent.width,document.extent.height,0);
            for (std::size_t i=0;i<raster.pixels.size();++i) {
                const auto *p=source.rgba.data()+4*i;
                raster.pixels[i]=(std::uint32_t(p[3])<<24)|(std::uint32_t(p[0])<<16)|(std::uint32_t(p[1])<<8)|p[2];
            }
            asset.frames.push_back(std::move(raster));
            std::vector<std::uint8_t>().swap(source.rgba);
        }
        document.assets.emplace_back(std::move(asset));
        iiSharedCanvas::LayerProperties properties{"video.layer",utf8(path.filename())};
        properties.artboardId=document.artboards.front().id;
        document.layers.emplace_back(iiSharedCanvas::VideoLayer{std::move(properties),iiSharedCanvas::StaticSource{"video"},{}});
        return CanvasFileResult{std::move(document),CanvasFileVersion{path,identity,0,false},{}};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the video file",std::current_exception());}
#else
    (void)stop;
    return ii::core::fail(ErrorCode::unsupported,"Video import is disabled in this build");
#endif
}
bool supportsCanvasInput(const std::filesystem::path &path) {return valid(path) || isCanvasImage(path);}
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
        const auto content=working?std::optional{contentIdentity(path)}:std::nullopt;
        iiSharedCanvas::Document document;
        const auto read=DocumentFile::readSnapshot(utf8(path),document);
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
        return CanvasFileResult{std::move(document),CanvasFileVersion{path,iiFileProvider::ObjectSource::inspect(path),working?before.revision:0,working,content}};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the canvas file",std::current_exception());}
}
ii::core::Result<CanvasFileResult> createCanvasFile(const std::filesystem::path &path,const iiSharedCanvas::Document &document) {
    if (!valid(path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute .iisc file path");
    try {
        DocumentFile file;
        const auto created=file.create(utf8(path),document);
        if (!created.ok()) return failure<CanvasFileResult>(created);
        const auto revision=file.revision();
        auto saved=*file.document();
        file.close();
        auto version=currentVersion(path,revision);
        if (!version) return ii::core::fail(version.error().code,
            "Canvas was created, but its saved version could not be verified: "+version.error().message,version.error().cause);
        return CanvasFileResult{std::move(saved),std::move(*version)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot create the canvas file",std::current_exception());}
}
ii::core::Result<CanvasFileResult> saveCanvasFile(const CanvasFileVersion &version,const iiSharedCanvas::Document &document) {
    if (!valid(version.path)) return ii::core::fail(ErrorCode::invalid_argument,"Choose an absolute .iisc file path");
    if (!version.working) return ii::core::fail(ErrorCode::unsupported,"Save this packed canvas as a new working file");
    try {
        if (!version.content || contentIdentity(version.path)!=*version.content)
            return ii::core::fail(ErrorCode::busy,"Canvas file was replaced or changed; reopen before saving");
        DocumentFile file;
        const auto opened=file.open(utf8(version.path));
        if (!opened.ok()) return failure<CanvasFileResult>(opened);
        auto afterOpen=contentMetadata(version.path);afterOpen.digest=version.content->digest;
        if (file.revision()!=version.revision || afterOpen!=*version.content)
            return ii::core::fail(ErrorCode::busy,"Canvas file changed; reopen before saving");
        const auto saved=file.edit([&](iiSharedCanvas::Document &draft){draft=document; return true;});
        if (!saved.ok()) return failure<CanvasFileResult>(saved);
        const auto revision=file.revision();
        auto confirmed=*file.document();
        file.close();
        auto current=currentVersion(version.path,revision);
        if (!current) return ii::core::fail(current.error().code,
            "Canvas was saved, but its saved version could not be verified: "+current.error().message,current.error().cause);
        return CanvasFileResult{std::move(confirmed),std::move(*current)};
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot save the canvas file",std::current_exception());}
}
}
