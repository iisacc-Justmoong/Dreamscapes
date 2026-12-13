#pragma once

#include "NativeExportAgent.h"
#include <chrono>
#include <functional>
#include <memory>
#include <optional>

namespace dreamscapes::native {
// An opt-in, token-authenticated local endpoint owned by one editor session.
// The host creates and closes it on the event-loop thread. Immutable document
// snapshots move to an injected worker; the live document is never mutated.
class ExportAgentLiveServer final {
  public:
    using Submit=std::function<bool(ii::runtime::Task)>;
    using EditorAvailable=std::function<bool()>;
    [[nodiscard]] static ii::core::Result<std::shared_ptr<ExportAgentLiveServer>> listen(
        ii::runtime::EventLoop &,std::shared_ptr<DocumentSession>,Submit,EditorAvailable,
        std::filesystem::path endpoint,std::string token);
    ~ExportAgentLiveServer();
    ExportAgentLiveServer(const ExportAgentLiveServer &)=delete;
    ExportAgentLiveServer &operator=(const ExportAgentLiveServer &)=delete;
    // Stop accepting requests and cooperatively cancel outstanding writes.
    void close();
  private:
    struct State;
    explicit ExportAgentLiveServer(std::shared_ptr<State>);
    std::shared_ptr<State> state_;
};

// The CLI/MCP host supplies a local endpoint and secret explicitly. The call
// owns its temporary event loop and returns after a reply or an optional,
// caller-specified timeout. No export-duration deadline is imposed by default.
// A lost connection may follow partial file writes; no retry is implicit.
[[nodiscard]] ExportAgentResult callCurrentExportAgent(std::string_view tool,const ii::json::Value &,
    std::string_view token,std::optional<std::chrono::milliseconds> timeout=std::nullopt);
} // namespace dreamscapes::native
