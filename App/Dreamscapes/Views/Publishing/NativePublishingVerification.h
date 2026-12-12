#pragma once
#include <iiSocialIntegration>
#include <chrono>
#include <stop_token>
#include <string>
#include <string_view>

namespace dreamscapes::publishing {
// These states distinguish a provider-confirmed read from an app-only token,
// a missing grant, rejection, and a transient or malformed provider response.
enum class ConnectionCheck {notChecked,checking,verified,tokenOnly,notConnected,denied,unavailable};
// Recorded scopes are local evidence, not a promise that a provider will
// accept a future write. A manual route never receives an automatic grant.
enum class PublishingCheck {unknown,scopesRecorded,missingScopes,manualOnly};
struct PublishingVerification final {
    ConnectionCheck connection=ConnectionCheck::notChecked;
    PublishingCheck publishing=PublishingCheck::unknown;
    std::string summary;
};

// Check only an injected account and transport. Requests are read-only and
// never publish or expose response bodies in the result. The transport must
// enforce HTTPS and must not follow redirects with the supplied bearer token.
// `now` is supplied by the caller so expiry checks have an explicit clock.
[[nodiscard]] PublishingVerification verifyPublishingAccount(std::string_view provider,
    const iiSocialIntegration::Account &,iiSocialIntegration::Transport &,
    std::chrono::system_clock::time_point now,std::stop_token = {});
}
