#pragma once
#include <iiSDKCore>
#include <iiSocialIntegration>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace dreamscapes::publishing {
// Sensitive values are process-local only. The authorization URL contains no
// client secret; the callback must be copied from the user's registered URI.
struct PinterestAuthorization final {std::string clientId,clientSecret,redirect,state,authorizationUrl;};
struct PinterestBoard final {std::string id,name;};
struct PinterestAuthorizationResult final {std::string grant;std::vector<PinterestBoard> boards;};
[[nodiscard]] ii::core::Result<PinterestAuthorization> beginPinterestAuthorization(
    std::string clientId,std::string clientSecret,std::string redirect);
// Match the exact registered redirect, a single code, and this attempt's
// unpredictable state before a browser callback can initiate token exchange.
[[nodiscard]] bool matchesPinterestCallback(const PinterestAuthorization &,std::string_view callback);
[[nodiscard]] ii::core::Result<PinterestAuthorizationResult> finishPinterestAuthorization(
    const PinterestAuthorization &,std::string_view callback,iiSocialIntegration::Transport &,std::stop_token = {});
// A refresh requires the user's own secret and refresh token, which must only
// be read from and written to device-local protected storage.
[[nodiscard]] ii::core::Result<std::string> refreshPinterestAuthorization(
    std::string_view grant,iiSocialIntegration::Transport &,std::stop_token = {});
}
