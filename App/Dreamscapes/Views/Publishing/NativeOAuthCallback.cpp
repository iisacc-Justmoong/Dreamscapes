#include "NativeOAuthCallback.h"
#include <iiNetwork/Wire.h>
#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>

namespace dreamscapes::publishing {
namespace {
using ii::core::ErrorCode;
ii::network::ServerResponse response(unsigned status,std::string message) {
    return {status,{{"Content-Type","text/plain; charset=utf-8"},{"Cache-Control","no-store"},
        {"Referrer-Policy","no-referrer"},{"X-Content-Type-Options","nosniff"},
        {"Content-Security-Policy","default-src 'none'"}},std::move(message)};
}
}
std::optional<std::string> matchingOAuthCode(std::string_view redirect,std::string_view state,std::string_view callback) {
    const auto split=callback.find('?');
    if (state.empty() || split==callback.npos || callback.substr(0,split)!=redirect || callback.find('#')!=callback.npos) return {};
    callback.remove_prefix(split+1);std::string code,receivedState;std::set<std::string> seen;
    while (!callback.empty()) {
        const auto end=callback.find('&');auto part=callback.substr(0,end);const auto equals=part.find('=');
        if (equals==part.npos) return {};
        auto key=ii::network::wire::percent_decode(part.substr(0,equals));auto value=ii::network::wire::percent_decode(part.substr(equals+1));
        if (!key || !value || !seen.insert(*key).second) return {};
        if (*key=="code") code=*value;else if (*key=="state") receivedState=*value;
        if (end==callback.npos) break;callback.remove_prefix(end+1);
    }
    if (code.empty() || code.size()>8192 || receivedState!=state ||
        !std::ranges::all_of(code,[](unsigned char c){return c>=0x21 && c<=0x7e;})) return {};
    return code;
}
OAuthCallback::OAuthCallback(ii::runtime::EventLoop &loop,std::string path,Accept accept)
    :sender_(loop.sender()),server_(loop),accept_(std::move(accept)),path_(std::move(path)) {
    if (!accept_ || (path_!="/oauth/pinterest" && path_!="/oauth/mastodon"))
        throw std::invalid_argument("OAuth callback receiver requires an allowed path and validator");
}
std::shared_ptr<OAuthCallback> OAuthCallback::create(ii::runtime::EventLoop &loop,std::string path,Accept accept) {
    return std::shared_ptr<OAuthCallback>(new OAuthCallback(loop,std::move(path),std::move(accept)));
}
OAuthCallback::~OAuthCallback() {if (owner_==std::this_thread::get_id()) close();}
ii::core::Result<std::string> OAuthCallback::start() {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"OAuth callback requires its owner thread");
    if (active_) return ii::core::fail(ErrorCode::busy,"OAuth callback is already open");
    ii::network::ServerLimits limits;limits.connections=4;limits.header_bytes=8192;limits.body_bytes=1024;
    limits.response_bytes=4096;limits.request_timeout=std::chrono::seconds(5);limits.response_timeout=std::chrono::seconds(5);
    ii::network::ListenerOptions options;options.reuse_address=false;
    const std::weak_ptr<OAuthCallback> weak=shared_from_this();
    if (!server_.listen({ii::network::IpAddress::loopback(),0},[weak](const auto &request) {
        if (auto self=weak.lock()) return self->receive(request);
        return response(410,"This authorization is no longer active.");
    },limits,options)) return ii::core::fail(ErrorCode::failed,"Cannot open a local authorization callback");
    host_="127.0.0.1:"+std::to_string(server_.port());redirect_="http://"+host_+path_;
    active_=true;claimed_=false;return redirect_;
}
ii::network::ServerResponse OAuthCallback::receive(const ii::network::ServerRequest &request) {
    const auto host=request.headers.find("host");
    if (!active_ || claimed_ || request.method!="GET" || !request.body.empty() || !request.peer_endpoint ||
        !request.peer_endpoint->address.is_loopback() || host==request.headers.end() || host->second!=host_ ||
        !request.target.starts_with(path_+"?") || request.target.size()>8192)
        return response(400,"Invalid or expired authorization response.");
    const auto callback="http://"+host_+request.target;
    bool accepted=false;try {accepted=accept_(callback);} catch (...) {}
    if (!accepted) return response(400,"Invalid or expired authorization response.");
    claimed_=true;
    // Allow the browser response to flush before retiring the listener. The
    // callback is already single-use while the grace period is active.
    const std::weak_ptr<OAuthCallback> weak=shared_from_this();
    (void)sender_.after(std::chrono::seconds(2),[weak] {if (auto self=weak.lock()) self->close();});
    return response(200,"Authorization received. Return to Dreamscapes.");
}
void OAuthCallback::close() {
    if (owner_!=std::this_thread::get_id() || !active_) return;
    active_=false;claimed_=false;server_.close();redirect_.clear();host_.clear();
}
}
