#include "Dreamscapes/Native/NativeArtboardExportService.h"
#include "Dreamscapes/Native/NativeCanvasFiles.h"
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include "Dreamscapes/Native/NativeExportAgent.h"
#include "Dreamscapes/Native/NativeExportMcp.h"
#include <iiFileProvider>
#include <iiVisualCodec/VideoCodec.h>
#include <iiVisualCodec/ImageCodec.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace fs=std::filesystem;
namespace video=ii::visual::video;
namespace image=ii::visual::image;
using namespace dreamscapes::native;
using namespace iiSharedCanvas;
using Value=ii::json::Value;
using Object=Value::Object;
using Array=Value::Array;
namespace {
void check(bool value,const char *message){if (!value) throw std::runtime_error(message);}
template<class T>T take(ii::core::Result<T> value){if(!value)throw std::runtime_error(value.error().message);return std::move(*value);}
std::string json(const Value &value){auto result=ii::json::stringify(value);if(!result)throw std::runtime_error(result.error().message);return *result;}
std::vector<std::uint8_t> pixels(const fs::path &path) {
    const auto bytes=iiFileProvider::native::File::read(path);
    auto decoded=image::decode(std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size()));
    if(!decoded)throw std::runtime_error(decoded.error().message);return decoded->rgba;
}
}
int main() try {
    iiFileProvider::native::TemporaryDirectory root(fs::canonical(DREAMSCAPES_TEST_RESOURCES));
    check(root.isValid(),"Cannot create media test directory");
    const auto input=root.path()/"source.mp4";
    std::vector<std::uint8_t> encoded;std::size_t offset=0;
    video::StreamOutput sink{
        [&](std::span<const std::uint8_t> bytes)->image::Result<void>{
            if(offset+bytes.size()>encoded.size())encoded.resize(offset+bytes.size());
            std::copy(bytes.begin(),bytes.end(),encoded.begin()+offset);offset+=bytes.size();return {};
        },
        [&](std::uint64_t position)->image::Result<void>{offset=static_cast<std::size_t>(position);return {};}};
    video::EncodeOptions codec;codec.container=video::Container::mp4;codec.codec=video::Codec::mpeg4;codec.time_base={1,120};
    constexpr std::uint64_t sampleFrames=4200ULL*48000/120;
    video::StreamAudio audio{48000,2,sampleFrames,192000,
        [](std::uint64_t first,std::span<float> output)->video::Result<void>{
            for(std::size_t i=0;i<output.size()/2;++i) {
                const auto sample=.3F*std::sin(float(first+i)*.04F);output[2*i]=sample;output[2*i+1]=sample;
            }
            return {};
        }};
    auto generated=video::encode_sequence_stream(16,16,4200,
        [](std::size_t frame)->image::Result<image::Image>{
            image::Image result;result.width=16;result.height=16;result.rgba.resize(16*16*4);
            for(std::size_t i=0;i<16*16;++i){result.rgba[4*i]=frame<4199?255:0;
                result.rgba[4*i+2]=frame<4199?0:255;result.rgba[4*i+3]=255;}return result;
        },sink,audio,codec);
    check(bool(generated),"Cannot generate long video with audio");
    iiFileProvider::native::File::write(input,std::string(reinterpret_cast<const char *>(encoded.data()),encoded.size()));
    auto imported=take(importCanvasVideo(input,{},root.path()));
    auto &document=imported.document;
    const auto *source=std::get_if<VideoAsset>(&document.assets.front());
    check(source && source->encoded && source->frames.empty() && source->encoded->frameCount==4200 &&
          document.timeline.frameCount==4200 && document.audioAssets.size()==1 && document.audioAssets[0].encoded,
          "Import did not retain long compressed video and audio");
    const auto first=resolveDocumentVideo(document,0,imported.media);
    const auto last=resolveDocumentVideo(document,4199,imported.media);
    check(first.error.empty() && last.error.empty() && first.frames.size()==1 && last.frames.size()==1 &&
          ((first.frames[0].pixels.pixels[0]>>16)&255)>150 && (last.frames[0].pixels.pixels[0]&255)>150,
          "Requested source frames do not match the video timeline");
    std::vector<float> block(2048);
    std::array<float,2> initialAudio{};
    auto initial=readDocumentAudio(document.audioAssets[0],352,initialAudio,imported.media);
    check(initial && initialAudio[0]>.15F && initialAudio[1]>.15F,
          "Imported audio did not retain its position relative to the first video frame");
    auto late=readDocumentAudio(document.audioAssets[0],sampleFrames-1024,block,imported.media);
    check(bool(late) && std::ranges::any_of(block,[](float x){return std::abs(x)>.1F;}),
          "Late timeline audio was lost");
    auto delayed=document.audioAssets[0];delayed.encoded->leadingSilence=500;delayed.encoded->sourceOffset=200;
    auto aligned=readDocumentAudio(delayed,0,block,imported.media);
    check(bool(aligned) && std::ranges::all_of(std::span(block).first(1000),[](float x){return x==0;}) &&
          std::ranges::any_of(std::span(block).subspan(1000),[](float x){return std::abs(x)>.1F;}),
          "Audio lead and source trim were not applied in samples");
    auto board=document.artboards.front();board.id="second";board.name="Second";document.artboards.push_back(board);
    auto layer=document.layers.front();auto &videoLayer=std::get<VideoLayer>(layer);
    videoLayer.properties.id="second-layer";videoLayer.properties.artboardId="second";document.layers.push_back(std::move(layer));
    const auto file=root.path()/"saved.iisc";
    auto saved=take(createCanvasFile(file,document,imported.media));
    check(iiFileProvider::native::File::remove(input),"Cannot remove original fixture");
    auto loaded=take(openCanvasFile(file));
    check(loaded.document.timeline.frameCount==4200 && loaded.media,
          "A saved document depended on the original video path");
    auto thumbnail=take(previewCanvasFile(file));
    check(thumbnail.width==16 && thumbnail.height==16 && !thumbnail.pixels.empty() &&
          ((thumbnail.pixels.front()>>16)&255)>150,
          "The saved long-video document could not render its first-frame thumbnail");
    // Applying generated media is an explicit editor action. Its captured
    // artboard survives a later selection change, and saving an existing
    // media-free document must atomically add the compressed video and audio.
    Document target;target.extent={32,16};target.timeline={{120,1},2};
    target.artboards={Artboard{"target-a","A",{{0,0},{16,16}}},Artboard{"target-b","B",{{16,0},{16,16}}}};
    const auto targetFile=root.path()/"target.iisc";
    auto targetSaved=take(createCanvasFile(targetFile,target));
    auto targetSession=DocumentSession::create();
    check(bool(targetSession->attach(targetSaved.document,"target.iisc")) &&
          bool(targetSession->selectArtboard("target-b")),"Cannot prepare captured generation target");
    const auto capturedGeneration=targetSession->documentGeneration.get();
    auto generatedVideo=std::get<VideoAsset>(loaded.document.assets.front());
    check(bool(targetSession->insertGeneratedVideo(capturedGeneration,"target-a",std::move(generatedVideo),1,
          "Generated",loaded.document.audioAssets,loaded.media)),"Cannot apply generated audio and video to its captured target");
    const auto *applied=targetSession->document();
    check(applied && applied->timeline.frameCount==4201 && applied->audioTracks.size()==1 &&
          targetSession->selectedArtboard.get()=="target-b" &&
          layerProperties(applied->layers.front()).artboardId==std::optional<std::string>{"target-a"},
          "Generated media changed the active selection or lost its captured target");
    auto targetResult=take(saveCanvasFile(targetSaved.version,*applied,targetSession->media()));
    const auto targetReopened=take(openCanvasFile(targetFile));
    const auto appliedLast=resolveDocumentVideo(targetReopened.document,4200,targetReopened.media);
    std::vector<float> appliedAudio(2048);
    auto appliedSound=readDocumentAudio(targetReopened.document.audioAssets.front(),sampleFrames-1024,
                                        appliedAudio,targetReopened.media);
    check(targetResult.version.storageVersion>=3 && appliedLast.error.empty() && appliedLast.frames.size()==1 &&
          (appliedLast.frames.front().pixels.pixels[0]&255)>150 && appliedSound &&
          std::ranges::any_of(appliedAudio,[](float value){return std::abs(value)>.1F;}),
          "Saving an existing document lost generated video or timeline audio");
    const auto cliDir=root.path()/"cli",mcpDir=root.path()/"mcp",liveDir=root.path()/"live",videoDir=root.path()/"video";
    for (const auto &dir:{cliDir,mcpDir,liveDir,videoDir}) iiFileProvider::native::File::createDirectories(dir);
    std::vector<std::string> words{"write","--file",file.string(),"--destination",cliDir.string(),"--format","image",
        "--canvas","second","--frame","4200","--canvas","artboard.imported","--frame","1"};
    std::vector<std::string_view> arguments;for (const auto &word:words) arguments.push_back(word);
    std::istringstream in;std::ostringstream out,errors;const ExportAgentLicense allow=[] {return true;};
    check(runExportAgentCli(arguments,in,out,errors,allow,{})==0,"CLI could not export document media");
    const auto blue=pixels(cliDir/"01-Second.png"),red=pixels(cliDir/"02-source.png");
    check(blue[2]>150 && red[0]>150,"CLI lost selection order or per-canvas frames");
    auto request=Value(Object{{"source",Value("file")},{"path",Value(file.string())},{"destination",Value(mcpDir.string())},
        {"format",Value("image")},{"canvases",Value(Array{
            Value(Object{{"id",Value("second")},{"frame",Value(4200)}}),
            Value(Object{{"id",Value("artboard.imported")},{"frame",Value(1)}})})}});
    const auto rpc=[&](int id,std::string method,Value params) {
        return Value(Object{{"jsonrpc",Value("2.0")},{"id",Value(id)},{"method",Value(std::move(method))},{"params",std::move(params)}});
    };
    std::ostringstream script;script<<json(rpc(1,"initialize",Value(Object{{"protocolVersion",Value("2025-06-18")},
        {"capabilities",Value(Object{})},{"clientInfo",Value(Object{{"name",Value("test")},{"version",Value("1")}})}})))<<'\n';
    script<<json(Value(Object{{"jsonrpc",Value("2.0")},{"method",Value("notifications/initialized")}}))<<'\n';
    script<<json(rpc(2,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},{"arguments",request}})))<<'\n';
    std::istringstream rpcIn(script.str());std::ostringstream rpcOut;
    check(serveExportMcp(rpcIn,rpcOut,[&](auto tool,const auto &args){return dispatchExportAgent(tool,args,allow,{});}) &&
          fs::exists(mcpDir/"01-Second.png") && pixels(mcpDir/"01-Second.png")[2]>150,
          "MCP could not export the same saved media");
    auto session=DocumentSession::create();
    check(bool(session->attach(loaded.document,"Unsaved",true,loaded.media)) &&
          bool(session->renameArtboard("second","Edited")),"Cannot prepare an unsaved editor document");
    ExportAgentRequest live;live.operation=ExportAgentRequest::Operation::write;live.destination=liveDir;
    live.options.numberedFiles=true;live.selection={{"second",4199},{"artboard.imported",0}};
    check(executeExportSnapshot(live,*session->snapshot(),std::make_shared<std::atomic_bool>(false),session->media()).ok &&
          pixels(liveDir/"01-Edited.png")[2]>150,"Unsaved editor export lost media or current edits");
    auto shortDocument=loaded.document;shortDocument.timeline.frameCount=2;
    for(auto &track:shortDocument.audioTracks)for(auto &clip:track.clips)clip.durationFrames=2;
    ArtboardExportOptions videoOptions;videoOptions.format=ArtboardExportFormat::mp4;videoOptions.numberedFiles=true;
    const auto written=writeArtboardExports(shortDocument,{{"artboard.imported",0}},videoDir,
        std::make_shared<std::atomic_bool>(false),videoOptions,loaded.media);
    check(written.error.empty() && written.written.size()==1,"Video export of document media failed");
    const auto containsAudio=[&](const fs::path &output) {
        const auto bytes=iiFileProvider::native::File::read(output);
        const auto movie=std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size());
        const auto streams=video::inspect_streams(movie);const auto decodedAudio=video::decode_audio(movie,1);
        return streams && streams->audio==1 && decodedAudio && std::ranges::any_of(decodedAudio->chunks,[](const auto &chunk){
            return std::ranges::any_of(chunk.samples,[](float value){return std::abs(value)>.05F;});});
    };
    check(containsAudio(videoDir/"01-source.mp4"),"Video export omitted document-owned timeline audio");
    // External entry points use the same lazy media source and mixer as the
    // editor. Use a two-frame timeline while retaining the long source file.
    const auto shortFile=root.path()/"short.iisc",cliVideo=root.path()/"cli-video",mcpVideo=root.path()/"mcp-video";
    check(bool(createCanvasFile(shortFile,shortDocument,loaded.media)),"Cannot save short media export fixture");
    iiFileProvider::native::File::createDirectories(cliVideo);iiFileProvider::native::File::createDirectories(mcpVideo);
    std::vector<std::string> videoWords{"write","--file",shortFile.string(),"--destination",cliVideo.string(),
                                        "--format","video","--canvas","artboard.imported"};
    std::vector<std::string_view> videoArguments;for (const auto &word:videoWords) videoArguments.push_back(word);
    std::istringstream videoIn;std::ostringstream videoOut,videoErrors;
    check(runExportAgentCli(videoArguments,videoIn,videoOut,videoErrors,allow,{})==0 &&
          containsAudio(cliVideo/"01-source.mp4"),"CLI video export lost timeline audio");
    auto videoRequest=Value(Object{{"source",Value("file")},{"path",Value(shortFile.string())},
        {"destination",Value(mcpVideo.string())},{"format",Value("video")},
        {"canvases",Value(Array{Value(Object{{"id",Value("artboard.imported")}})})}});
    std::ostringstream videoScript;
    videoScript<<json(rpc(1,"initialize",Value(Object{{"protocolVersion",Value("2025-06-18")},
        {"capabilities",Value(Object{})},{"clientInfo",Value(Object{{"name",Value("test")},{"version",Value("1")}})}})))<<'\n';
    videoScript<<json(Value(Object{{"jsonrpc",Value("2.0")},{"method",Value("notifications/initialized")}}))<<'\n';
    videoScript<<json(rpc(2,"tools/call",Value(Object{{"name",Value("dreamscapes_export_canvases")},
                                                   {"arguments",videoRequest}})))<<'\n';
    std::istringstream videoRpcIn(videoScript.str());std::ostringstream videoRpcOut;
    check(serveExportMcp(videoRpcIn,videoRpcOut,[&](auto tool,const auto &args){return dispatchExportAgent(tool,args,allow,{});}) &&
          containsAudio(mcpVideo/"01-source.mp4"),"MCP video export lost timeline audio");
} catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
