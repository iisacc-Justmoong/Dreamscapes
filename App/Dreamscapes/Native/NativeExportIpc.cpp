#include "NativeExportIpc.h"
#include <iiNetwork/Local.h>
#include <openssl/crypto.h>
#include <limits>
#include <map>
#include <thread>

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
using Value=ii::json::Value;
using Object=Value::Object;
constexpr std::size_t messageLimit=1024*1024,peerLimit=16;

std::string utf8(const std::filesystem::path &path) {const auto text=path.u8string();return {text.begin(),text.end()};}
bool validToken(std::string_view token) {return token.size()>=32 && token.size()<=256 && token.find('\0')==token.npos;}
const Value *field(const Object &object,std::string_view key) {
    const auto found=object.find(key);return found==object.end()?nullptr:&found->second;
}
std::optional<std::string> text(const Object &object,std::string_view key) {
    const auto *value=field(object,key);if (!value) return {};
    const auto result=value->get<std::string>();return result?std::optional(result->get()):std::nullopt;
}
std::string encodeResult(const ExportAgentResult &result) {
    auto encoded=ii::json::stringify(result.value,{.output_bytes=messageLimit-1,.string_bytes=messageLimit-1});
    if (encoded) return *encoded+"\n";
    return "{\"ok\":false,\"error\":\"Export response exceeds the output limit\",\"files\":[]}\n";
}
}

struct ExportAgentLiveServer::State final : std::enable_shared_from_this<State> {
    struct Peer final : std::enable_shared_from_this<Peer> {
        std::weak_ptr<State> owner;
        std::uint64_t id;
        std::unique_ptr<ii::network::LocalSocket> socket;
        std::shared_ptr<std::atomic_bool> canceled;
        std::string input;
        bool requested=false;
        Peer(std::weak_ptr<State> state,std::uint64_t key,std::unique_ptr<ii::network::LocalSocket> stream)
            :owner(std::move(state)),id(key),socket(std::move(stream)) {}
        // Exactly one authenticated, bounded request is admitted per stream.
        void receive();
    };
    ii::runtime::EventLoop::Sender sender;
    ii::network::LocalServer server;
    std::shared_ptr<DocumentSession> document;
    Submit submit;
    EditorAvailable editorAvailable;
    std::filesystem::path endpoint;
    std::string token;
    std::map<std::uint64_t,std::shared_ptr<Peer>> peers;
    ii::core::ObservableSubscription restrictionObserver;
    std::uint64_t next=0;
    bool active=true;
    State(ii::runtime::EventLoop &loop,std::shared_ptr<DocumentSession> source,Submit worker,
          EditorAvailable available,std::filesystem::path path,std::string secret)
        :sender(loop.sender()),server(loop),document(std::move(source)),submit(std::move(worker)),
         editorAvailable(std::move(available)),endpoint(std::move(path)),token(std::move(secret)) {}
    void remove(std::uint64_t id) {
        const auto found=peers.find(id);if (found==peers.end()) return;
        if (found->second->canceled) found->second->canceled->store(true);
        peers.erase(found);
    }
    void finish(std::uint64_t id,const ExportAgentResult &result) {
        const auto found=peers.find(id);if (!active || found==peers.end()) return;
        auto peer=found->second;
        if (!peer->socket->write(encodeResult(result))) {remove(id);return;}
        peer->socket->close(true);
        if (!peer->socket->is_connected()) remove(id);
    }
    void accept(std::unique_ptr<ii::network::LocalSocket> socket) {
        if (!active || !socket || peers.size()>=peerLimit || next==std::numeric_limits<std::uint64_t>::max()) {
            if (socket) socket->close();return;
        }
        const auto id=++next;auto peer=std::make_shared<Peer>(weak_from_this(),id,std::move(socket));
        const std::weak_ptr<Peer> weak=peer;
        peer->socket->receive_limit(messageLimit);peer->socket->send_limit(messageLimit);
        peer->socket->readable=[weak]{if (auto value=weak.lock()) value->receive();};
        peer->socket->disconnected=[weak]{if (auto value=weak.lock()) if (auto state=value->owner.lock()) state->remove(value->id);};
        peer->socket->failed=[weak](std::string){if (auto value=weak.lock()) if (auto state=value->owner.lock()) state->remove(value->id);};
        peers.emplace(id,std::move(peer));
    }
    void close() {
        if (!active) return;active=false;restrictionObserver={};server.close();
        auto closing=std::move(peers);peers.clear();
        for (auto &[id,peer]:closing) {(void)id;if (peer->canceled) peer->canceled->store(true);peer->socket->close();}
        token.clear();submit={};editorAvailable={};document.reset();
    }
};

void ExportAgentLiveServer::State::Peer::receive() {
    auto state=owner.lock();if (!state || !state->active || requested) return;
    try {
        const auto bytes=socket->read();
        if (bytes.size()>messageLimit-input.size()) {state->remove(id);return;}
        input+=bytes;const auto end=input.find('\n');if (end==std::string::npos) return;
        requested=true;
        if (end+1!=input.size()) {state->finish(id,exportAgentFailure("Invalid local export request"));return;}
        auto parsed=ii::json::parse(std::string_view(input).substr(0,end),{.input_bytes=messageLimit,.string_bytes=messageLimit});
        if (!parsed) {state->finish(id,exportAgentFailure("Invalid local export request"));return;}
        const auto object=parsed->get<Object>();
        if (!object || object->get().size()!=3) {state->finish(id,exportAgentFailure("Invalid local export request"));return;}
        const auto credential=text(object->get(),"token"),tool=text(object->get(),"tool");
        const auto *arguments=field(object->get(),"arguments");
        const bool authorized=credential && credential->size()==state->token.size() &&
            CRYPTO_memcmp(credential->data(),state->token.data(),state->token.size())==0;
        input.clear();
        if (!authorized) {state->finish(id,exportAgentFailure("Current editor authorization failed"));return;}
        if (!tool || !arguments) {state->finish(id,exportAgentFailure("Invalid local export request"));return;}
        auto request=parseExportAgentRequest(*tool,*arguments);
        if (!request || request->source!=ExportAgentRequest::Source::current || request->location!=state->endpoint) {
            state->finish(id,exportAgentFailure(request?"The requested editor endpoint does not match":request.error().message));return;
        }
        if (!state->editorAvailable || !state->editorAvailable() || !state->document->hasDocument.get()) {
            state->finish(id,exportAgentFailure("No current editor document is available"));return;
        }
        auto snapshot=state->document->snapshot();
        if (!snapshot) {state->finish(id,exportAgentFailure("No current editor document is available"));return;}
        if (request->operation==ExportAgentRequest::Operation::inspect) {state->finish(id,inspectExportDocument(*snapshot));return;}
        if (state->document->readOnly.get()) {state->finish(id,exportAgentFailure("Export is unavailable in view-only mode"));return;}
        if (auto valid=validateArtboardExport(*snapshot,request->selection,request->options);!valid) {
            state->finish(id,exportAgentFailure(valid.error().message));return;
        }
        canceled=std::make_shared<std::atomic_bool>(false);auto flag=canceled;
        auto media=state->document->media();
        const auto weak=owner;const auto key=id;auto sender=state->sender;
        const bool accepted=state->submit([weak,key,sender,snapshot=std::move(snapshot),request=std::move(*request),flag,media=std::move(media)]() mutable {
            ExportAgentResult result;
            try {result=executeExportSnapshot(request,*snapshot,flag,media);}
            catch (...) {result=exportAgentFailure("Current editor export worker failed");}
            (void)sender.post([weak,key,result=std::move(result)]() mutable {if (auto active=weak.lock()) active->finish(key,result);});
        });
        if (!accepted) state->finish(id,exportAgentFailure("Export worker is unavailable"));
    } catch (...) {state->finish(id,exportAgentFailure("Current editor request failed"));}
}

ExportAgentLiveServer::ExportAgentLiveServer(std::shared_ptr<State> state):state_(std::move(state)) {}
ExportAgentLiveServer::~ExportAgentLiveServer() {close();}
ii::core::Result<std::shared_ptr<ExportAgentLiveServer>> ExportAgentLiveServer::listen(
        ii::runtime::EventLoop &loop,std::shared_ptr<DocumentSession> document,Submit submit,EditorAvailable available,
        std::filesystem::path endpoint,std::string token) {
    if (!document || !submit || !available || !validToken(token) || !endpoint.is_absolute() || endpoint.lexically_normal()!=endpoint)
        return ii::core::fail(ErrorCode::invalid_argument,"A document, worker, absolute endpoint and token of at least 32 bytes are required");
    try {
        auto state=std::make_shared<State>(loop,std::move(document),std::move(submit),std::move(available),std::move(endpoint),std::move(token));
        const std::weak_ptr<State> weak=state;
        state->server.accepted=[weak](auto socket){if (auto value=weak.lock()) value->accept(std::move(socket));};
        auto listening=state->server.listen({utf8(state->endpoint)});
        if (!listening) return ii::core::fail(ErrorCode::failed,"Cannot listen on the export agent endpoint: "+listening.error().message);
        state->restrictionObserver=state->document->readOnly.observe([weak](bool restricted,std::uint64_t){
            if (restricted) if (auto value=weak.lock()) for (const auto &[id,peer]:value->peers) {
                (void)id;if (peer->canceled) peer->canceled->store(true);
            }
        });
        return std::shared_ptr<ExportAgentLiveServer>(new ExportAgentLiveServer(std::move(state)));
    } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot start the export agent endpoint",std::current_exception());}
}
void ExportAgentLiveServer::close() {if (state_) {state_->close();state_.reset();}}

ExportAgentResult callCurrentExportAgent(std::string_view tool,const Value &arguments,std::string_view token,
                                         std::optional<std::chrono::milliseconds> timeout) {
    if (!validToken(token))
        return exportAgentFailure("Current editor requires an export agent token of at least 32 bytes");
    if (timeout && *timeout<=std::chrono::milliseconds::zero())
        return exportAgentFailure("Current editor timeout must be positive");
    auto request=parseExportAgentRequest(tool,arguments);
    if (!request || request->source!=ExportAgentRequest::Source::current)
        return exportAgentFailure(request?"Current editor source required":request.error().message);
    auto outgoing=ii::json::stringify(Value(Object{{"token",Value(token)},{"tool",Value(tool)},{"arguments",arguments}}),
                                      {.output_bytes=messageLimit-1,.string_bytes=messageLimit-1});
    if (!outgoing) return exportAgentFailure("Current editor request exceeds the input limit");
    outgoing->push_back('\n');
    try {
        ii::runtime::EventLoop loop;ii::network::LocalSocket socket(loop);
        std::string received;std::optional<ExportAgentResult> result;
        socket.connected=[&]{if (!socket.write(*outgoing)) result=exportAgentFailure("Cannot send the current editor request");};
        socket.readable=[&]{
            const auto bytes=socket.read();
            if (bytes.size()>messageLimit-received.size()) {result=exportAgentFailure("Current editor response exceeds the limit");return;}
            received+=bytes;const auto end=received.find('\n');if (end==std::string::npos) return;
            if (end+1!=received.size()) {result=exportAgentFailure("Invalid current editor response");return;}
            auto parsed=ii::json::parse(std::string_view(received).substr(0,end),{.input_bytes=messageLimit,.string_bytes=messageLimit});
            if (!parsed) {result=exportAgentFailure("Invalid current editor response");return;}
            const auto object=parsed->get<Object>();
            const auto *ok=object?field(object->get(),"ok"):nullptr;
            if (!ok) {result=exportAgentFailure("Invalid current editor response");return;}
            const auto flag=ok->get<bool>();
            if (!flag) result=exportAgentFailure("Invalid current editor response");
            else result=ExportAgentResult{flag->get(),std::move(*parsed)};
        };
        socket.failed=[&](std::string){if (!result) result=exportAgentFailure("Cannot connect to the current editor");};
        socket.disconnected=[&]{if (!result) result=exportAgentFailure("Current editor disconnected before replying");};
        ii::network::StreamOptions options;options.receive_bytes=messageLimit;options.pending_bytes=messageLimit;
        auto connected=socket.connect({utf8(request->location)},options);
        if (!connected) return exportAgentFailure("Cannot connect to the current editor");
        const auto started=std::chrono::steady_clock::now();
        while (!result && (!timeout || std::chrono::steady_clock::now()-started<*timeout)) {
            (void)loop.poll();std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        socket.close();
        return result?std::move(*result):exportAgentFailure("Current editor request timed out; files may have been written");
    } catch (...) {return exportAgentFailure("Current editor request failed");}
}
} // namespace dreamscapes::native
