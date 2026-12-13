#include "NativeExportAgent.h"
#include "NativeExportMcp.h"
#include <charconv>
#include <iostream>
#include <limits>
#include <optional>

namespace dreamscapes::native {
namespace {
using Value=ii::json::Value;
using Object=Value::Object;
using Array=Value::Array;
constexpr std::string_view usage=
    "Dreamscapes export inspect (--file ABSOLUTE_IISC | --current ABSOLUTE_SOCKET)\n"
    "Dreamscapes export write (--file ABSOLUTE_IISC | --current ABSOLUTE_SOCKET) "
    "--destination ABSOLUTE_DIRECTORY --format image|video [--profile ID] "
    "--canvas ID [--frame ONE_BASED] [--canvas ID ...]\n"
    "Dreamscapes export mcp\n"
    "For images, --frame must follow each --canvas. Video exports the full timeline.\n"
    "A current-editor connection uses DREAMSCAPES_EXPORT_AGENT_TOKEN.\n";

int printResult(const ExportAgentResult &result,std::ostream &output) {
    const auto text=ii::json::stringify(result.value);
    if (!text) return 1;
    output<<*text<<'\n';return output && result.ok?0:1;
}
struct CanvasArgument final {std::string id;std::optional<std::uint64_t> frame;};
}

int runExportAgentCli(std::span<const std::string_view> args,std::istream &input,std::ostream &output,
                      std::ostream &error,const ExportAgentLicense &license,const ExportAgentCurrent &current) try {
    auto dispatch=[&](std::string_view tool,const Value &value){return dispatchExportAgent(tool,value,license,current);};
    if (args.size()==1 && args[0]=="mcp") return serveExportMcp(input,output,dispatch)?0:1;
    if (args.empty() || (args.size()==1 && (args[0]=="--help" || args[0]=="help"))) {output<<usage;return args.empty()?2:0;}
    const bool inspect=args[0]=="inspect",write=args[0]=="write";
    if (!inspect && !write) {error<<usage;return 2;}
    Object fields;std::vector<CanvasArgument> canvases;bool haveSource=false;
    for (std::size_t index=1;index<args.size();++index) {
        const auto option=args[index];
        if (index+1>=args.size()) return printResult(exportAgentFailure("An option is missing its value"),output);
        const std::string value(args[++index]);
        if (option=="--file" || option=="--current") {
            if (haveSource) return printResult(exportAgentFailure("Choose exactly one document source"),output);
            haveSource=true;fields.emplace("source",Value(option=="--file"?"file":"current"));
            fields.emplace(option=="--file"?"path":"endpoint",Value(value));
        } else if (option=="--destination" || option=="--format" || option=="--profile") {
            if (!write) return printResult(exportAgentFailure("This option is only valid for export"),output);
            const auto key=option=="--destination"?"destination":option=="--format"?"format":"profile";
            if (!fields.emplace(key,Value(value)).second) return printResult(exportAgentFailure("An option was repeated"),output);
        } else if (option=="--canvas" && write) {
            canvases.push_back({value,{}});
        } else if (option=="--frame" && write) {
            if (canvases.empty() || canvases.back().frame) return printResult(exportAgentFailure("Each --frame must follow one --canvas"),output);
            std::uint64_t frame=0;const auto parsed=std::from_chars(value.data(),value.data()+value.size(),frame);
            if (parsed.ec!=std::errc{} || parsed.ptr!=value.data()+value.size() || !frame)
                return printResult(exportAgentFailure("Frame numbers start at 1"),output);
            canvases.back().frame=frame;
        } else return printResult(exportAgentFailure("Unknown export option"),output);
    }
    if (write) {
        Array list;list.reserve(canvases.size());
        for (auto &canvas:canvases) {
            Object item{{"id",Value(std::move(canvas.id))}};
            if (canvas.frame) item.emplace("frame",Value(*canvas.frame));
            list.emplace_back(std::move(item));
        }
        fields.emplace("canvases",Value(std::move(list)));
    }
    return printResult(dispatch(inspect?"dreamscapes_inspect_canvases":"dreamscapes_export_canvases",Value(std::move(fields))),output);
} catch (const std::exception &) {
    // MCP stdout is a JSON-RPC stream, so a transport failure belongs on stderr.
    if (args.size()==1 && args[0]=="mcp") {error<<"Export MCP failed\n";return 1;}
    return printResult(exportAgentFailure("Invalid CLI arguments or export failure"),output);
}
} // namespace dreamscapes::native
