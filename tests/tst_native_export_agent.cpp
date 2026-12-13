#include "Dreamscapes/Native/NativeExportAgent.h"
#include "Dreamscapes/Native/NativeExportIpc.h"
#include "Dreamscapes/Native/NativeExportMcp.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include <iiFileProvider>
#include <iiAgentApplicationInterface>
#include <iiVisualCodec>
#if DREAMSCAPES_VIDEO_EXPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <algorithm>
#include <chrono>
#include <cmath>
#include <expected>
#include <filesystem>
#include <future>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace fs=std::filesystem;
using namespace dreamscapes::native;
using namespace iiSharedCanvas;
using Value=ii::json::Value;
using Object=Value::Object;
using Array=Value::Array;
namespace {
void check(bool ok,const char *message) {if (!ok) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
template<class T,class E>T take(std::expected<T,E> value) {
    if (!value) throw std::runtime_error(std::string(value.error().message));return std::move(*value);
}
std::string json(const Value &value) {auto output=ii::json::stringify(value);if (!output) throw std::runtime_error(output.error().message);return *output;}
Value parse(std::string_view source) {auto value=ii::json::parse(source);if (!value) throw std::runtime_error(value.error().message);return std::move(*value);}
const Value &get(const Value &value,std::string_view key) {auto field=value.find(key);if (!field) throw std::runtime_error("Missing JSON field");return field->get();}
std::string text(const Value &value) {auto result=value.get<std::string>();if (!result) throw std::runtime_error("Expected JSON text");return result->get();}
bool boolean(const Value &value) {auto result=value.get<bool>();if (!result) throw std::runtime_error("Expected JSON boolean");return result->get();}
std::string pathText(const fs::path &path) {auto value=path.u8string();return {value.begin(),value.end()};}
Object input(std::string source,const fs::path &location) {
    return {{"source",Value(source)},{source=="file"?"path":"endpoint",Value(pathText(location))}};
}
Value exportInput(Object fields,const fs::path &destination,std::string format,Array canvases) {
    fields.emplace("destination",Value(pathText(destination)));fields.emplace("format",Value(std::move(format)));
    fields.emplace("canvases",Value(std::move(canvases)));return Value(std::move(fields));
}
Value canvas(std::string id,std::optional<int> frame={}) {
    Object result{{"id",Value(std::move(id))}};if (frame) result.emplace("frame",Value(*frame));return Value(std::move(result));
}
std::vector<std::uint8_t> imageAt(const fs::path &path) {
    const auto bytes=iiFileProvider::native::File::read(path);
    auto decoded=ii::visual::image::decode(std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size()));
    if (!decoded) throw std::runtime_error(decoded.error().message);return decoded->rgba;
}
Document fixture() {
    Document doc;doc.extent={40,16};doc.timeline={{24,1},2};
    doc.artboards={Artboard{"a","First",{{0,0},{16,16}},0xff000000,true},
                   Artboard{"b","Second",{{20,0},{16,16}},0xff000000,true}};
    for (const auto &[id,color]:std::vector<std::pair<std::string,std::uint32_t>>{
        {"red",0xffff0000},{"green",0xff00ff00},{"blue",0xff0000ff},{"yellow",0xffffff00}})
        doc.assets.emplace_back(RasterAsset{id,makeRasterLayer(16,16,color)});
    LayerProperties a{"layer-a","A"};a.artboardId="a";LayerProperties b{"layer-b","B"};b.artboardId="b";
    doc.layers.emplace_back(DynamicBitmapLayer{a,KeyframedSource{{0,1}}});
    doc.layers.emplace_back(DynamicBitmapLayer{b,KeyframedSource{{0,1}}});
    doc.frames={{0,{{"layer-a","red"},{"layer-b","blue"}}},{1,{{"layer-a","green"},{"layer-b","yellow"}}}};
    doc.audioAssets.push_back({"sound",48000,1,std::vector<std::int16_t>(4000,16384)});
    doc.audioTracks.push_back({"track","Audio",false,0,{{"clip","Clip","sound",0,2,0,0,true}}});
    return doc;
}
Value rpc(int id,std::string method,Value params) {
    return Value(Object{{"jsonrpc",Value("2.0")},{"id",Value(id)},{"method",Value(std::move(method))},{"params",std::move(params)}});
}
}

int main() try {
    iiFileProvider::native::TemporaryDirectory root(fs::canonical(DREAMSCAPES_TEST_RESOURCES));
    check(root.isValid(),"Cannot create agent test directory");
    const auto file=root.path()/"source.iisc";auto saved=fixture();(void)take(createCanvasFile(file,saved));
    const auto cliDir=root.path()/"cli";const auto mcpDir=root.path()/"mcp";const auto liveDir=root.path()/"live";
    const auto liveVideoDir=root.path()/"live-video";const auto canceledDir=root.path()/"canceled";
    const auto duplicateDir=root.path()/"duplicate";
    for (const auto &dir:{cliDir,mcpDir,liveDir,liveVideoDir,canceledDir,duplicateDir}) iiFileProvider::native::File::createDirectories(dir);
    const ExportAgentLicense allow=[] {return true;},deny=[] {return false;};
    auto inspected=dispatchExportAgent("dreamscapes_inspect_canvases",Value(input("file",file)),allow,{});
    check(inspected.ok && take(get(inspected.value,"canvases").get<Array>()).get().size()==2,
          "Saved-file inspection did not expose both canvas IDs");
    auto missingCanvases=input("file",file);
    missingCanvases.emplace("destination",Value(pathText(cliDir)));
    missingCanvases.emplace("format",Value(std::string("image")));
    check(!parseExportAgentRequest("dreamscapes_export_canvases",Value(missingCanvases)),
          "An export accepted missing canvases");
    missingCanvases.emplace("canvases",Value(std::string("not an array")));
    check(!parseExportAgentRequest("dreamscapes_export_canvases",Value(missingCanvases)),
          "An export accepted non-array canvases");
    auto missing=exportInput(input("file",file),cliDir,"image",{canvas("a")});
    check(!dispatchExportAgent("dreamscapes_export_canvases",missing,allow,{}).ok,
          "An image export accepted an unspecified frame");
    auto denied=exportInput(input("file",file),cliDir,"image",{canvas("a",1)});
    check(!dispatchExportAgent("dreamscapes_export_canvases",denied,deny,{}).ok && !fs::exists(cliDir/"01-First.png"),
          "Headless export bypassed the license decision");
    auto duplicate=exportInput(input("file",file),duplicateDir,"image",{canvas("a",1),canvas("a",2)});
    check(!dispatchExportAgent("dreamscapes_export_canvases",duplicate,allow,{}).ok && !fs::exists(duplicateDir/"01-First.png"),
          "An invalid repeated canvas created a partial export");

    std::vector<std::string> words{"write","--file",pathText(file),"--destination",pathText(cliDir),
        "--format","image","--canvas","b","--frame","2","--canvas","a","--frame","1"};
    std::vector<std::string_view> args;for (const auto &word:words) args.push_back(word);
    std::istringstream noInput;std::ostringstream cliOutput,cliError;
    check(runExportAgentCli(args,noInput,cliOutput,cliError,allow,{})==0 && boolean(get(parse(cliOutput.str()),"ok")),
          "CLI image export failed");
    auto second=imageAt(cliDir/"01-Second.png"),first=imageAt(cliDir/"02-First.png");
    check(second[0]>220 && second[1]>220 && second[2]<30 && first[0]>220 && first[1]<30,
          "CLI lost selection order or independent image frames");
    std::string invalidUtf8(1,static_cast<char>(0xff));
    std::vector<std::string_view> malformed{"inspect","--file",invalidUtf8};std::ostringstream invalidOutput,invalidError;
    int invalidStatus=0;
    try {invalidStatus=runExportAgentCli(malformed,noInput,invalidOutput,invalidError,allow,{});}
    catch (...) {throw std::runtime_error("Malformed CLI text escaped as an exception");}
    check(invalidStatus!=0 && !boolean(get(parse(invalidOutput.str()),"ok")),"Malformed CLI text was accepted");

    // Exercise real JSON-RPC framing and SDK MCP adapters without launching an app.
    std::ostringstream script;
    script<<json(rpc(1,"initialize",Value(Object{{"protocolVersion",Value("2025-06-18")},{"capabilities",Value(Object{})},
        {"clientInfo",Value(Object{{"name",Value("test")},{"version",Value("1")}})}})))<<'\n';
    script<<json(Value(Object{{"jsonrpc",Value("2.0")},{"method",Value("notifications/initialized")}}))<<'\n';
    script<<json(rpc(2,"tools/list",Value(Object{})))<<'\n';
    script<<json(rpc(3,"tools/call",Value(Object{{"name",Value("dreamscapes_inspect_canvases")},
        {"arguments",Value(input("file",file))}})))<<'\n';
#if DREAMSCAPES_VIDEO_EXPORT
    script<<json(rpc(4,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},
        {"arguments",exportInput(input("file",file),mcpDir,"video",{canvas("b"),canvas("a")})}})))<<'\n';
#else
    script<<json(rpc(4,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},
        {"arguments",exportInput(input("file",file),mcpDir,"image",{canvas("b",2),canvas("a",1)})}})))<<'\n';
#endif
    script<<json(rpc(5,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},
        {"arguments",missing}})))<<'\n';
    std::istringstream mcpInput(script.str());std::ostringstream mcpOutput;
    check(serveExportMcp(mcpInput,mcpOutput,[&](auto tool,const auto &value){return dispatchExportAgent(tool,value,allow,{});}),
          "MCP stdio server failed");
    std::istringstream lines(mcpOutput.str());std::vector<Value> replies;std::string line;
    while (std::getline(lines,line)) replies.push_back(parse(line));
    check(replies.size()==5 && text(get(get(replies[0],"result"),"protocolVersion"))=="2025-06-18" &&
          take(get(get(replies[1],"result"),"tools").get<Array>()).get().size()==2 &&
          boolean(get(get(get(replies[2],"result"),"structuredContent"),"ok")) &&
          boolean(get(get(get(replies[3],"result"),"structuredContent"),"ok")) &&
          boolean(get(get(replies[4],"result"),"isError")),"MCP discovery, execution or error reporting failed");
    const auto tools=take(get(get(replies[1],"result"),"tools").get<Array>()).get();
    const auto descriptor=std::ranges::find_if(tools,[](const auto &entry){return text(get(entry,"name"))=="dreamscapes_export_canvases";});
    check(descriptor!=tools.end(),"MCP export schema is missing");
    iiAgentApplicationInterface::CommandSchemaValidator validator;
    auto requiredFrame=validator.execute({json(get(*descriptor,"inputSchema")),json(missing)});
    auto acceptedImage=validator.execute({json(get(*descriptor,"inputSchema")),json(denied)});
    auto invalidVideo=validator.execute({json(get(*descriptor,"inputSchema")),
        json(exportInput(input("file",file),cliDir,"video",{canvas("a",1)}))});
    if (requiredFrame.status!=iiAgentApplicationInterface::Status::validation_failed || requiredFrame.valid)
        std::cerr<<"Schema validation status="<<int(requiredFrame.status)<<" valid="<<requiredFrame.valid
                 <<" diagnostic="<<requiredFrame.diagnostic<<'\n';
    check(requiredFrame.status==iiAgentApplicationInterface::Status::validation_failed && !requiredFrame.valid,
          "The MCP schema did not tell clients that each image needs a frame");
    check(acceptedImage.status==iiAgentApplicationInterface::Status::ok && acceptedImage.valid &&
          invalidVideo.status==iiAgentApplicationInterface::Status::validation_failed && !invalidVideo.valid,
          "The MCP schema rejected valid images or accepted a video frame selector");
#if DREAMSCAPES_VIDEO_EXPORT
    for (const auto &name:{"01-Second.mp4","02-First.mp4"}) {
        const auto bytes=iiFileProvider::native::File::read(mcpDir/name);
        const auto movie=std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size());
        const auto streams=ii::visual::video::inspect_streams(movie);const auto audio=ii::visual::video::decode_audio(movie,1);
        check(streams && streams->audio==1 && audio && !audio->chunks.empty(),"MCP video lost its timeline audio");
    }
#else
    check(fs::exists(mcpDir/"01-Second.png") && fs::exists(mcpDir/"02-First.png"),"MCP image order changed");
#endif

    auto session=DocumentSession::create();auto unsaved=fixture();
    unsaved.frames[1].keyframes[1].assetId="green";
    unsaved.audioAssets[0].samples.assign(4000,8192);
    good(session->attach(unsaved,"Unsaved.iisc",true));
    ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> jobs;bool editorVisible=true;
    // Native Unix sockets have a short path limit; the temporary directory
    // already has a randomized name, so reserve a one-character endpoint.
    const std::string token(48,'q');const auto endpoint=root.path()/"s";
    auto overlong=ExportAgentLiveServer::listen(loop,session,[&](ii::runtime::Task task){jobs.push_back(std::move(task));return true;},
        [&]{return editorVisible;},root.path()/std::string(128,'s'),token);
    check(!overlong,"An endpoint exceeding the native socket limit was accepted");
    auto server=take(ExportAgentLiveServer::listen(loop,session,[&](ii::runtime::Task task){jobs.push_back(std::move(task));return true;},
        [&]{return editorVisible;},endpoint,token));
    auto drive=[&](auto action,bool replaceAfterCapture=false,bool restrictAfterCapture=false) {
        auto result=std::async(std::launch::async,std::move(action));
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);bool replaced=false;
        while (result.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready && std::chrono::steady_clock::now()<deadline) {
            (void)loop.poll();
            if (!jobs.empty()) {
                auto task=std::move(jobs.front());jobs.erase(jobs.begin());
                if (replaceAfterCapture && !replaced) {good(session->attach(saved,"Replacement.iisc"));replaced=true;}
                if (restrictAfterCapture) good(session->setReadOnly(true));
                std::thread worker(std::move(task));worker.join();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(result.wait_for(std::chrono::milliseconds(0))==std::future_status::ready,"Live agent request timed out");
        return result.get();
    };
    auto current=[&](std::string_view tool,const Value &value,std::string_view secret,bool replaceAfterCapture=false,bool restrictAfterCapture=false) {
        return drive([&,tool,secret]{return callCurrentExportAgent(tool,value,secret,std::chrono::seconds(20));},replaceAfterCapture,restrictAfterCapture);
    };
    const auto liveInspect=Value(input("current",endpoint));
    check(current("dreamscapes_inspect_canvases",liveInspect,token).ok,"Live editor inspection failed");
    check(!current("dreamscapes_inspect_canvases",liveInspect,std::string(48,'z')).ok,"Live editor accepted a wrong token");
    const auto liveExport=exportInput(input("current",endpoint),liveDir,"image",{canvas("b",2)});
    check(current("dreamscapes_export_canvases",liveExport,token,true).ok,"Live editor export failed");
    const auto livePixels=imageAt(liveDir/"01-Second.png");
    check(livePixels[1]>220 && livePixels[0]<30,"Live export did not use the captured unsaved document");
    good(session->attach(unsaved,"Unsaved.iisc",true));
    std::vector<std::string> liveWords{"inspect","--current",pathText(endpoint)};
    const auto liveCli=drive([&] {
        std::vector<std::string_view> views;for (const auto &word:liveWords) views.push_back(word);
        std::istringstream in;std::ostringstream out,err;
        const auto status=runExportAgentCli(views,in,out,err,allow,[&](auto tool,const auto &value){
            return callCurrentExportAgent(tool,value,token,std::chrono::seconds(20));});
        return std::pair{status,out.str()};
    });
    check(liveCli.first==0 && boolean(get(parse(liveCli.second),"ok")),"CLI could not inspect the current editor");
#if DREAMSCAPES_VIDEO_EXPORT
    std::ostringstream liveScript;
    liveScript<<json(rpc(1,"initialize",Value(Object{{"protocolVersion",Value("2025-11-25")},{"capabilities",Value(Object{})},
        {"clientInfo",Value(Object{{"name",Value("test")},{"version",Value("1")}})}})))<<'\n';
    liveScript<<json(Value(Object{{"jsonrpc",Value("2.0")},{"method",Value("notifications/initialized")}}))<<'\n';
    liveScript<<json(rpc(2,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},
        {"arguments",exportInput(input("current",endpoint),liveVideoDir,"video",{canvas("b"),canvas("a")})}})))<<'\n';
    const auto liveMcp=drive([&] {
        std::istringstream in(liveScript.str());std::ostringstream out;
        check(serveExportMcp(in,out,[&](auto tool,const auto &value){return dispatchExportAgent(tool,value,allow,
            [&](auto name,const auto &arguments){return callCurrentExportAgent(name,arguments,token,std::chrono::seconds(20));});}),
            "Live MCP transport failed");return out.str();
    });
    std::istringstream liveLines(liveMcp);std::getline(liveLines,line);std::getline(liveLines,line);
    check(!boolean(get(get(parse(line),"result"),"isError")),"MCP could not export the current editor");
    for (const auto &name:{"01-Second.mp4","02-First.mp4"}) {
        const auto bytes=iiFileProvider::native::File::read(liveVideoDir/name);
        const auto movie=std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size());
        const auto audio=ii::visual::video::decode_audio(movie,1);
        check(audio && !audio->chunks.empty(),"Live MCP video did not contain timeline audio");
        bool audible=false;for (const auto &chunk:audio->chunks) for (float sample:chunk.samples) if (std::abs(sample)>.1f) audible=true;
        check(audible,"Live MCP video audio was silent");
    }
#endif
    const auto canceledExport=exportInput(input("current",endpoint),canceledDir,"image",{canvas("a",1)});
    check(!current("dreamscapes_export_canvases",canceledExport,token,false,true).ok && !fs::exists(canceledDir/"01-First.png"),
          "A queued live export continued after access became view-only");
    good(session->setReadOnly(false));
    good(session->setReadOnly(true));
    check(!current("dreamscapes_export_canvases",liveExport,token).ok,"Live export bypassed view-only mode");
    good(session->setReadOnly(false));editorVisible=false;
    check(!current("dreamscapes_inspect_canvases",liveInspect,token).ok,"A hidden editor was exposed as current");
    server->close();
    std::cout<<"Dreamscapes export CLI, MCP and current editor contracts passed\n";
    return 0;
} catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
