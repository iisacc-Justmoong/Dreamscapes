#pragma once
#include <iiSDKCore>
#include <iiSocialIntegration>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace dreamscapes::publishing {
// Public application registration values are supplied by the product, never by
// the customer. Native uploads remain disabled until Buffer confirms the route.
struct BufferClientConfig final {
    std::string clientId,redirectUri;
    bool nativeUploadApproved=false;
    // Sign-in is closed until the exact HTTPS redirect serves the reviewed
    // callback page. Tests may inject a ready callback without deployment.
    bool callbackReady=false;
};
// Transient PKCE state is process-local and must never be logged or persisted.
struct BufferAuthorization final {
    BufferClientConfig config;
    std::string verifier,state,url;
};
// Both tokens are secrets. A host may persist this value only in device-local
// protected storage. Refresh tokens rotate and must be replaced atomically.
struct BufferGrant final {
    std::string accessToken,refreshToken,scopes;
    std::int64_t expiresAt=0;
};
struct BufferOrganization final {std::string id,name;};
struct BufferChannel final {
    std::string id,name,service,type;
    bool disconnected=false,locked=false,queuePaused=false,hasDevice=false,defaultToReminders=false;
};
struct BufferAsset final {std::string id,type,altText;};
// A thread is a single Buffer mutation containing these ordered post parts.
// Assets are already uploaded and remain associated with their own part.
struct BufferThreadPost final {std::string text;std::vector<BufferAsset> assets;};
// `unknown` means a mutation may have succeeded and must be checked in Buffer
// before another attempt. A successful queue response is not publication.
struct BufferQueueResult final {
    bool accepted=false,unknown=false;
    std::string postId,status,message;
};
[[nodiscard]] ii::core::Result<BufferAuthorization> beginBufferAuthorization(const BufferClientConfig &);
[[nodiscard]] ii::core::Result<BufferGrant> exchangeBufferAuthorization(const BufferAuthorization &,std::string_view callback,
    iiSocialIntegration::Transport &,std::int64_t now,std::stop_token = {});
// The host must consume the old refresh token before calling and persist the
// returned replacement before any further API operation. Never retry ambiguity.
[[nodiscard]] ii::core::Result<BufferGrant> refreshBufferAuthorization(const BufferClientConfig &,const BufferGrant &,
    iiSocialIntegration::Transport &,std::int64_t now,std::stop_token = {});
[[nodiscard]] std::optional<std::string> encodeBufferGrant(const BufferGrant &);
[[nodiscard]] std::optional<BufferGrant> decodeBufferGrant(std::string_view);
[[nodiscard]] ii::core::Result<std::vector<BufferOrganization>> bufferOrganizations(
    const BufferGrant &,iiSocialIntegration::Transport &,std::stop_token = {});
[[nodiscard]] ii::core::Result<std::vector<BufferChannel>> bufferChannels(
    const BufferGrant &,std::string_view organizationId,iiSocialIntegration::Transport &,std::stop_token = {});
[[nodiscard]] ii::core::Result<BufferAsset> bufferUploadImage(const BufferClientConfig &,const BufferGrant &,
    std::string_view organizationId,const std::filesystem::path &,iiSocialIntegration::Transport &,std::stop_token = {});
// The channel comes from an explicitly selected organization and must be fresh.
// Notification delivery is explicit; it does not imply automatic publication.
[[nodiscard]] BufferQueueResult bufferQueuePost(const BufferGrant &,const BufferChannel &,std::string_view text,
    const std::vector<BufferAsset> &,bool notification,bool aiAssisted,iiSocialIntegration::Transport &,std::stop_token = {});
// Only a single post or a consecutive reply chain supported by Buffer is valid.
// This pure preflight performs no account, network, or media operations.
[[nodiscard]] bool bufferPlanSupported(const iiSocialIntegration::PublicationPlan &) noexcept;
// Sends a whole supported thread in one mutation; an ambiguous result must be
// reconciled before retry. Buffer's queue acceptance is not publication.
[[nodiscard]] BufferQueueResult bufferQueuePosts(const BufferGrant &,const BufferChannel &,
    const std::vector<BufferThreadPost> &,bool notification,bool aiAssisted,iiSocialIntegration::Transport &,std::stop_token = {});
[[nodiscard]] std::string_view bufferPlatform(std::string_view service) noexcept;
}
