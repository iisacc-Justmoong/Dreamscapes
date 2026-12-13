#pragma once

#include "NativeExportAgent.h"
#include <functional>
#include <iosfwd>

namespace dreamscapes::native {
// The host injects all command authority. MCP stdio owns neither the document
// nor a destination and never writes diagnostics to the protocol stream.
using ExportMcpDispatch=std::function<ExportAgentResult(std::string_view,const ii::json::Value &)>;
[[nodiscard]] bool serveExportMcp(std::istream &,std::ostream &,const ExportMcpDispatch &);
} // namespace dreamscapes::native
