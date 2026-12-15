#pragma once

#include "NativeArtboardExportService.h"
#include <iiJson>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace dreamscapes::native {

// An agent request owns its paths and ordered canvas identities. Image frame
// numbers are converted from the public one-based contract to zero-based
// iiSharedCanvas frames before this value is constructed.
struct ExportAgentRequest final {
    enum class Operation { inspect, write } operation=Operation::inspect;
    enum class Source { file, current } source=Source::file;
    std::filesystem::path location,destination;
    std::vector<ArtboardExportSelection> selection;
    ArtboardExportOptions options;
};

// A failed operation may still report files written before a later failure.
// The owned JSON value can cross an agent transport without borrowing the app.
struct ExportAgentResult final {
    bool ok=false;
    ii::json::Value value;
};

// Decode a tool invocation without acquiring file, network or document access.
// The caller supplies the complete JSON arguments; duplicate or unknown
// fields, invalid paths, missing image frames and ambiguous sources fail.
[[nodiscard]] ii::core::Result<ExportAgentRequest> parseExportAgentRequest(
    std::string_view tool,const ii::json::Value &arguments);
// Return a detached description of the caller-owned immutable document.
[[nodiscard]] ExportAgentResult inspectExportDocument(const iiSharedCanvas::Document &);
// Execute a validated request on an immutable snapshot. The caller owns the
// authorization decision, cancellation flag and supplied destination path.
[[nodiscard]] ExportAgentResult executeExportSnapshot(const ExportAgentRequest &,
    const iiSharedCanvas::Document &,const std::shared_ptr<std::atomic_bool> &,const DocumentMediaRead &media = {});
// Produce the same structured failure for CLI, MCP and live IPC clients.
[[nodiscard]] ExportAgentResult exportAgentFailure(std::string,std::vector<std::string> written={});

// The outer program supplies a fresh license decision and live-session
// transport. Both callbacks are synchronous and retain no caller buffers.
using ExportAgentLicense=std::function<bool()>;
using ExportAgentCurrent=std::function<ExportAgentResult(std::string_view,const ii::json::Value &)>;
[[nodiscard]] ExportAgentResult dispatchExportAgent(std::string_view tool,const ii::json::Value &,
    const ExportAgentLicense &,const ExportAgentCurrent &);

// Parse the public CLI and route either one JSON response or an MCP stdio
// session. All streams and authority callbacks are injected by the application.
[[nodiscard]] int runExportAgentCli(std::span<const std::string_view>,std::istream &,std::ostream &,
    std::ostream &,const ExportAgentLicense &,const ExportAgentCurrent &);

} // namespace dreamscapes::native
