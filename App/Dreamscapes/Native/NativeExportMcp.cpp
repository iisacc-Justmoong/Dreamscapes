#include "NativeExportMcp.h"
#include <iiAgentApplicationInterface>
#include <array>
#include <istream>
#include <ostream>
#include <set>

namespace dreamscapes::native {
namespace {
using Value=ii::json::Value;
using Object=Value::Object;
namespace agent=iiAgentApplicationInterface;
constexpr std::size_t messageLimit=1024*1024;

// Schemas describe the public, one-based frame contract. The host still
// validates every invocation and never treats a schema as authorization.
constexpr std::string_view inspectSchema=R"JSON({"type":"object","properties":{"source":{"type":"string","enum":["file","current"]},"path":{"type":"string","minLength":1,"description":"Absolute normalized .iisc path."},"endpoint":{"type":"string","minLength":1,"description":"Absolute local socket of the current editor."}},"required":["source"],"oneOf":[{"properties":{"source":{"const":"file"}},"required":["path"],"not":{"required":["endpoint"]}},{"properties":{"source":{"const":"current"}},"required":["endpoint"],"not":{"required":["path"]}}],"additionalProperties":false})JSON";
constexpr std::string_view exportSchema=R"JSON({"type":"object","properties":{"source":{"type":"string","enum":["file","current"]},"path":{"type":"string","minLength":1,"description":"Absolute normalized .iisc path."},"endpoint":{"type":"string","minLength":1,"description":"Absolute local socket of the current editor."},"destination":{"type":"string","minLength":1,"description":"Existing absolute output directory."},"format":{"type":"string","enum":["image","video"]},"profile":{"type":"string","minLength":1,"description":"Optional platform profile ID; omit for original dimensions."},"canvases":{"type":"array","minItems":1,"maxItems":4096,"description":"Ordered selection; files are numbered 01 onward in this order.","items":{"type":"object","properties":{"id":{"type":"string","minLength":1},"frame":{"type":"integer","minimum":1,"description":"One-based image frame; required for images and omitted for video."}},"required":["id"],"additionalProperties":false}}},"required":["source","destination","format","canvases"],"oneOf":[{"properties":{"source":{"const":"file"}},"required":["path"],"not":{"required":["endpoint"]}},{"properties":{"source":{"const":"current"}},"required":["endpoint"],"not":{"required":["path"]}}],"allOf":[{"if":{"properties":{"format":{"const":"image"}},"required":["format"]},"then":{"properties":{"canvases":{"items":{"required":["frame"]}}}}},{"if":{"properties":{"format":{"const":"video"}},"required":["format"]},"then":{"properties":{"canvases":{"items":{"not":{"required":["frame"]}}}}}}],"additionalProperties":false})JSON";

std::vector<agent::ApplicationCommandDescriptor> commands() {
    return {
        {"dreamscapes_inspect_canvases","dreamscapes.export","List canvas IDs, dimensions and timeline frames for a saved file or current editor.",std::string(inspectSchema),{},{}},
        {"dreamscapes_export_canvases","dreamscapes.export","Export ordered canvases. Image frame numbers are one-based; video includes audible timeline audio.",std::string(exportSchema),{},{}},
    };
}
const Value *field(const Object &object,std::string_view key) {
    const auto found=object.find(key);return found==object.end()?nullptr:&found->second;
}
std::optional<std::string> text(const Object &object,std::string_view key) {
    const auto *value=field(object,key);if (!value) return {};
    const auto result=value->get<std::string>();return result?std::optional(result->get()):std::nullopt;
}
std::string encode(const Value &value) {
    auto result=ii::json::stringify(value,{.output_bytes=messageLimit,.string_bytes=messageLimit});
    return result?std::move(*result):std::string{};
}
std::string rpcError(const Value &id,int code,std::string_view message) {
    return encode(Value(Object{{"jsonrpc",Value("2.0")},{"id",id},
        {"error",Value(Object{{"code",Value(code)},{"message",Value(message)}})}}));
}
// Read one bounded newline-delimited record, draining an oversized record so
// the next request cannot be mistaken for its continuation.
bool readLine(std::istream &input,std::string &line,bool &oversized) {
    line.clear();oversized=false;char ch=0;bool any=false;
    while (input.get(ch)) {
        any=true;if (ch=='\n') return true;
        if (line.size()<messageLimit) line.push_back(ch);else oversized=true;
    }
    return any;
}
}

bool serveExportMcp(std::istream &input,std::ostream &output,const ExportMcpDispatch &dispatch) {
    if (!dispatch) return false;
    const auto published=commands();agent::McpCommandAdapter adapter;
    bool initialized=false,ready=false;std::string line;bool oversized=false;
    while (readLine(input,line,oversized)) {
        std::string reply;
        if (oversized) reply=rpcError(Value(),-32700,"MCP message exceeds the input limit");
        else {
            const auto parsed=ii::json::parse(line,{.input_bytes=messageLimit,.string_bytes=messageLimit});
            const auto object=parsed?parsed->get<Object>():ii::core::Result<std::reference_wrapper<const Object>>{ii::core::fail(ii::core::ErrorCode::invalid_argument,"Invalid JSON")};
            const auto method=object?text(object->get(),"method"):std::nullopt;
            const Value *id=object?field(object->get(),"id"):nullptr;
            if (method=="notifications/initialized" && initialized && !id) {ready=true;continue;}
            if (method=="initialize" && initialized && id) reply=rpcError(*id,-32600,"MCP is already initialized");
            else if (method && *method!="initialize" && *method!="ping" && !ready && id)
                reply=rpcError(*id,-32002,"MCP is not initialized");
            else {
                agent::McpCommandInput request;request.message=line;request.published=published;
                auto converted=adapter.execute(request);reply=std::move(converted.response);
                if (method=="initialize" && converted.status==agent::Status::ok && id && !reply.empty()) {
                    initialized=true;
                    // SDK negotiation defaults to its latest version. Reply
                    // with the requested version when it is one we support.
                    auto response=ii::json::parse(reply);
                    const auto body=response?response->get<Object>():ii::core::Result<std::reference_wrapper<const Object>>{ii::core::fail(ii::core::ErrorCode::invalid_argument,"Invalid response")};
                    const auto *params=object?field(object->get(),"params"):nullptr;
                    const auto paramsObject=params?params->get<Object>():ii::core::Result<std::reference_wrapper<const Object>>{ii::core::fail(ii::core::ErrorCode::invalid_argument,"Invalid params")};
                    if (body && paramsObject) {
                        auto top=body->get();const auto result=field(top,"result");
                        const auto resultObject=result?result->get<Object>():ii::core::Result<std::reference_wrapper<const Object>>{ii::core::fail(ii::core::ErrorCode::invalid_argument,"Invalid result")};
                        if (resultObject) {
                            auto details=resultObject->get();
                            const auto version=text(paramsObject->get(),"protocolVersion");
                            const std::set<std::string,std::less<>> supported{"2024-11-05","2025-03-26","2025-06-18","2025-11-25"};
                            if (version && supported.contains(*version)) details.insert_or_assign("protocolVersion",Value(*version));
                            details.insert_or_assign("serverInfo",Value(Object{{"name",Value("Dreamscapes Export")},{"version",Value("0.1.0")}}));
                            top.insert_or_assign("result",Value(std::move(details)));reply=encode(Value(std::move(top)));
                        }
                    }
                }
                if (converted.invocation) {
                    auto arguments=ii::json::parse(converted.invocation->arguments_json,{.input_bytes=messageLimit,.string_bytes=messageLimit});
                    auto result=arguments?dispatch(converted.invocation->command,*arguments):exportAgentFailure("Invalid tool arguments");
                    auto serialized=encode(result.value);
                    if (serialized.empty()) {result=exportAgentFailure("Export response exceeds the output limit");serialized=encode(result.value);}
                    agent::McpCommandInput completed;completed.operation=agent::McpCommandOperation::result;
                    completed.request_id_json=converted.request_id_json;
                    completed.result.status=result.ok?agent::Status::ok:agent::Status::handler_failed;
                    if (result.ok) completed.result.output_json=std::move(serialized);
                    else completed.result.diagnostic=std::move(serialized);
                    reply=adapter.execute(completed).response;
                }
            }
        }
        if (!reply.empty()) {output<<reply<<'\n'<<std::flush;if (!output) return false;}
    }
    return input.eof();
}
} // namespace dreamscapes::native
