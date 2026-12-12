#pragma once
#include <iiSDKCore>
#include <iiSocialIntegration>
#include <stop_token>
#include <string>
#include <string_view>

namespace dreamscapes::publishing {
// A pending authorization is confined to the application process. It is not a
// view model and must never be logged or serialized; the verifier binds a
// received or manually entered code to this particular authorization attempt.
struct MastodonAuthorization final {
    std::string instance,clientId,clientSecret,verifier,authorizationUrl,redirect,state;
};
// Register one client with the user-selected HTTPS instance. The injected
// transport is the only network authority; no browser or storage is accessed.
// PKCE requires a Mastodon server that supports S256 (4.3 or newer).
[[nodiscard]] ii::core::Result<MastodonAuthorization> beginMastodonAuthorization(
    std::string_view instance,iiSocialIntegration::Transport &,std::stop_token = {},std::string_view redirect = {});
// Exchange the single-use code and return a user-owned local grant. The caller
// must place the result only in device-local protected storage and discard the
// pending authorization after this call, including on failure.
[[nodiscard]] ii::core::Result<std::string> finishMastodonAuthorization(
    const MastodonAuthorization &,std::string_view code,iiSocialIntegration::Transport &,std::stop_token = {});
}
