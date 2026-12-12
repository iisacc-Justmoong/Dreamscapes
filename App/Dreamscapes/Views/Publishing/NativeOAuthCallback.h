#pragma once
#include <iiNetwork/Server.h>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace dreamscapes::publishing {
// Match an exact registered redirect, one code and the random OAuth state.
// Untrusted or malformed callbacks never produce a code.
[[nodiscard]] std::optional<std::string> matchingOAuthCode(std::string_view redirect,std::string_view state,std::string_view callback);
// A short-lived, IPv4-loopback-only OAuth receiver. It owns no provider
// credentials. The caller validates the state and schedules token exchange;
// the handler must never log or expose the callback URL or its query.
class OAuthCallback final : public std::enable_shared_from_this<OAuthCallback> {
  public:
    using Accept=std::function<bool(std::string)>;
    static std::shared_ptr<OAuthCallback> create(ii::runtime::EventLoop &,std::string path,Accept);
    ~OAuthCallback();
    // Opens an ephemeral port on 127.0.0.1 and returns the exact redirect URI
    // to register with the provider before authorization.
    [[nodiscard]] ii::core::Result<std::string> start();
    void close();
    [[nodiscard]] const std::string &redirect() const noexcept {return redirect_;}
  private:
    OAuthCallback(ii::runtime::EventLoop &,std::string,Accept);
    [[nodiscard]] ii::network::ServerResponse receive(const ii::network::ServerRequest &);
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    ii::network::HttpServer server_;
    Accept accept_;
    std::string path_,redirect_,host_;
    bool claimed_=false,active_=false;
};
}
