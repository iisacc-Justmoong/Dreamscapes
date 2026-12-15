#include "NativeExportAgent.h"
#include "NativeCanvasFiles.h"
#include "NativeRemakeExport.h"
#include "NativeRemakeExportProfiles.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <set>

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
using Value=ii::json::Value;
using Object=Value::Object;
using Array=Value::Array;

// A field lookup borrows only the immutable request object.
const Value *field(const Object &object,std::string_view key) {
    const auto found=object.find(key);return found==object.end()?nullptr:&found->second;
}
std::optional<std::string> text(const Object &object,std::string_view key) {
    const auto *item=field(object,key);if (!item) return {};
    const auto value=item->get<std::string>();if (!value || value->get().find('\0')!=std::string::npos) return {};
    return value->get();
}
std::optional<std::uint64_t> positiveInteger(const Value &item) {
    if (const auto value=item.get<std::uint64_t>();value && value->get()>0) return value->get();
    if (const auto value=item.get<std::int64_t>();value && value->get()>0) return static_cast<std::uint64_t>(value->get());
    return {};
}
bool knownFields(const Object &object,const std::set<std::string,std::less<>> &allowed) {
    return std::ranges::all_of(object,[&](const auto &item){return allowed.contains(item.first);});
}
ii::core::Result<std::filesystem::path> absolutePath(const std::optional<std::string> &value) {
    if (!value || value->empty()) return ii::core::fail(ErrorCode::invalid_argument,"An absolute path is required");
    auto result=ii::core::path_from_utf8(*value);
    if (!result || !result->is_absolute() || result->lexically_normal()!=*result)
        return ii::core::fail(ErrorCode::invalid_argument,"Paths must be absolute, normalized UTF-8 paths");
    return *result;
}
Array outputPaths(const std::vector<std::string> &paths) {
    Array result;result.reserve(paths.size());for (const auto &path:paths) result.emplace_back(path);return result;
}
}

ii::core::Result<ExportAgentRequest> parseExportAgentRequest(std::string_view tool,const Value &arguments) {
    const auto object=arguments.get<Object>();
    if (!object) return ii::core::fail(ErrorCode::invalid_argument,"Tool arguments must be an object");
    const auto &fields=object->get();
    ExportAgentRequest request;
    if (tool=="dreamscapes_inspect_canvases") request.operation=ExportAgentRequest::Operation::inspect;
    else if (tool=="dreamscapes_export_canvases") request.operation=ExportAgentRequest::Operation::write;
    else return ii::core::fail(ErrorCode::invalid_argument,"Unknown export operation");
    const std::set<std::string,std::less<>> inspectFields{"source","path","endpoint"};
    const std::set<std::string,std::less<>> exportFields{"source","path","endpoint","destination","format","profile","canvases"};
    if (!knownFields(fields,request.operation==ExportAgentRequest::Operation::inspect?inspectFields:exportFields))
        return ii::core::fail(ErrorCode::invalid_argument,"Unknown export argument");
    const auto source=text(fields,"source");
    if (source=="file" && !field(fields,"endpoint")) {
        request.source=ExportAgentRequest::Source::file;
        auto path=absolutePath(text(fields,"path"));if (!path) return std::unexpected(path.error());request.location=std::move(*path);
    } else if (source=="current" && !field(fields,"path")) {
        request.source=ExportAgentRequest::Source::current;
        auto path=absolutePath(text(fields,"endpoint"));if (!path) return std::unexpected(path.error());request.location=std::move(*path);
    } else return ii::core::fail(ErrorCode::invalid_argument,"Choose exactly one file or current-editor source");
    if (request.operation==ExportAgentRequest::Operation::inspect) return request;
    auto directory=absolutePath(text(fields,"destination"));if (!directory) return std::unexpected(directory.error());
    request.destination=std::move(*directory);request.options.numberedFiles=true;
    const auto format=text(fields,"format");
    if (format=="image") request.options.format=ArtboardExportFormat::png;
    else if (format=="video") request.options.format=ArtboardExportFormat::mp4;
    else return ii::core::fail(ErrorCode::invalid_argument,"Format must be image or video");
    if (field(fields,"profile")) {
        const auto profile=text(fields,"profile");
        if (!profile || profile->empty()) return ii::core::fail(ErrorCode::invalid_argument,"Invalid export profile");
        if (*profile!="original") {
            auto profiles=parseRemakeExportProfiles(remakeExportProfilesJson);
            if (!profiles) return std::unexpected(profiles.error());
            const auto found=std::ranges::find_if(*profiles,[&](const auto &item){return item.id==*profile;});
            if (found==profiles->end()) return ii::core::fail(ErrorCode::invalid_argument,"Unknown export profile");
            request.options.outputExtent=found->extent;
        }
    }
    const auto *canvasField=field(fields,"canvases");
    if (!canvasField) return ii::core::fail(ErrorCode::invalid_argument,"Choose between 1 and 4096 canvases");
    const auto canvases=canvasField->get<Array>();
    if (!canvases || canvases->get().empty() || canvases->get().size()>4096)
        return ii::core::fail(ErrorCode::invalid_argument,"Choose between 1 and 4096 canvases");
    for (const auto &entry:canvases->get()) {
        const auto item=entry.get<Object>();
        if (!item || !knownFields(item->get(),{"id","frame"}))
            return ii::core::fail(ErrorCode::invalid_argument,"A canvas requires an id and image frame");
        const auto id=text(item->get(),"id");const auto *frame=field(item->get(),"frame");
        if (!id || id->empty() || id->size()>1024) return ii::core::fail(ErrorCode::invalid_argument,"Invalid canvas id");
        iiSharedCanvas::FrameIndex index=0;
        if (request.options.format==ArtboardExportFormat::png) {
            const auto number=frame?positiveInteger(*frame):std::nullopt;
            if (!number || *number>std::uint64_t(std::numeric_limits<iiSharedCanvas::FrameIndex>::max())+1)
                return ii::core::fail(ErrorCode::invalid_argument,"Each image canvas requires a one-based frame number");
            index=static_cast<iiSharedCanvas::FrameIndex>(*number-1);
        } else if (frame) return ii::core::fail(ErrorCode::invalid_argument,"Video exports use the complete timeline, not an image frame");
        request.selection.push_back({*id,index});
    }
    return request;
}

ExportAgentResult exportAgentFailure(std::string message,std::vector<std::string> written) {
    return {false,Value(Object{{"ok",Value(false)},{"error",Value(std::move(message))},{"files",Value(outputPaths(written))}})};
}
ExportAgentResult inspectExportDocument(const iiSharedCanvas::Document &document) {
    Array boards;boards.reserve(document.artboards.size());
    for (const auto &board:document.artboards) boards.emplace_back(Object{
        {"id",Value(board.id)},{"name",Value(board.name)},
        {"width",Value(board.region.extent.width)},{"height",Value(board.region.extent.height)}});
    return {true,Value(Object{{"ok",Value(true)},{"frame_count",Value(document.timeline.frameCount)},
        {"frame_rate_numerator",Value(document.timeline.frameRate.numerator)},
        {"frame_rate_denominator",Value(document.timeline.frameRate.denominator)},{"canvases",Value(std::move(boards))}})};
}
ExportAgentResult executeExportSnapshot(const ExportAgentRequest &request,const iiSharedCanvas::Document &document,
                                        const std::shared_ptr<std::atomic_bool> &canceled,const DocumentMediaRead &media) {
    if (request.operation==ExportAgentRequest::Operation::inspect) return inspectExportDocument(document);
    const auto result=writeArtboardExports(document,request.selection,request.destination,canceled,request.options,media);
    if (!result.error.empty()) return exportAgentFailure(result.error,result.written);
    return {true,Value(Object{{"ok",Value(true)},{"files",Value(outputPaths(result.written))}})};
}
ExportAgentResult dispatchExportAgent(std::string_view tool,const Value &arguments,const ExportAgentLicense &license,
                                     const ExportAgentCurrent &current) {
    try {
        auto request=parseExportAgentRequest(tool,arguments);
        if (!request) return exportAgentFailure(request.error().message);
        if (request->source==ExportAgentRequest::Source::current) {
            if (!current) return exportAgentFailure("Current editor transport is unavailable");
            return current(tool,arguments);
        }
        if (request->operation==ExportAgentRequest::Operation::write && (!license || !license()))
            return exportAgentFailure("Export is unavailable in view-only mode");
        auto loaded=openCanvasFile(request->location);
        if (!loaded) return exportAgentFailure(loaded.error().message);
        return executeExportSnapshot(*request,loaded->document,std::make_shared<std::atomic_bool>(false),loaded->media);
    } catch (const std::exception &error) {return exportAgentFailure(error.what());}
      catch (...) {return exportAgentFailure("Export request failed");}
}
} // namespace dreamscapes::native
