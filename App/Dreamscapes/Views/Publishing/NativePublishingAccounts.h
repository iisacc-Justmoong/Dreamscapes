#pragma once
#include "NativePublicationService.h"
#include "NativeMastodonAuthorization.h"
#include "NativePinterestAuthorization.h"
#include "NativeOAuthCallback.h"
#include "../Preferences/NativePreferencesWorkspace.h"
#include <iiAccountManager/NativeAccount.h>
#include <iiNetwork/Wire.h>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace dreamscapes::publishing {
// Validate the structure and minimum scopes of a grant; this does not prove
// the identity of the developer app or that a provider still accepts it.
[[nodiscard]] std::optional<iiSocialIntegration::Account> decodePublishingGrant(const ii::network::wire::Object &,std::string_view provider);
// Keep only the fields required for publication. Inputs and results contain
// secrets and must remain on this device, outside logs and presentation state.
// YouTube is excluded until the per-client project policy is resolved.
[[nodiscard]] std::optional<std::string> canonicalLocalPublishingGrant(std::string_view provider,std::string_view json);
[[nodiscard]] std::string localPublishingStoreKey(std::string_view provider);

// Reads local OS-protected grants on workers and projects them onto the owning
// event loop. No iisacc account session or server receives these credentials.
class PublishingAccounts final : public std::enable_shared_from_this<PublishingAccounts> {
  public:
    using Submit=std::function<bool(ii::runtime::Task)>;
    using ReadGrant=std::function<iisacc::accounts::native::SecretResult(std::string_view)>;
    using WriteGrant=std::function<bool(std::string_view,std::string_view)>;
    using OpenUrl=std::function<ii::core::Result<void>(std::string_view)>;
    using CopyText=std::function<ii::core::Result<void>(std::string_view)>;
    static std::shared_ptr<PublishingAccounts> create(ii::runtime::EventLoop &,Submit,
        std::shared_ptr<preferences::WorkspaceModel>,std::shared_ptr<PublicationService>,ReadGrant,
        WriteGrant = {},OpenUrl = {},std::shared_ptr<iiSocialIntegration::Transport> = {},CopyText = {});
    ~PublishingAccounts();
    void close();
  private:
    PublishingAccounts(ii::runtime::EventLoop &,Submit,std::shared_ptr<preferences::WorkspaceModel>,
        std::shared_ptr<PublicationService>,ReadGrant,WriteGrant,OpenUrl,std::shared_ptr<iiSocialIntegration::Transport>,CopyText);
    void start();
    [[nodiscard]] ii::core::Result<void> load(std::string,bool requested);
    [[nodiscard]] ii::core::Result<void> beginMastodon(std::string,bool automatic);
    [[nodiscard]] ii::core::Result<void> finishMastodon(std::string);
    [[nodiscard]] ii::core::Result<void> beginPinterest(std::string,std::string,std::string);
    [[nodiscard]] ii::core::Result<void> finishPinterest(std::string);
    [[nodiscard]] ii::core::Result<void> choosePinterestBoard(int);
    [[nodiscard]] ii::core::Result<std::string> preparePinterestCallback();
    void cancelMastodon();
    ii::runtime::EventLoop::Sender sender_;
    ii::runtime::EventLoop *loop_;
    Submit submit_;
    ReadGrant read_;
    WriteGrant write_;
    OpenUrl open_;
    CopyText copy_;
    std::shared_ptr<iiSocialIntegration::Transport> transport_;
    std::optional<MastodonAuthorization> mastodon_;
    std::optional<PinterestAuthorization> pinterest_;
    std::optional<PinterestAuthorizationResult> pinterestResult_;
    std::shared_ptr<OAuthCallback> pinterestCallback_,mastodonCallback_;
    std::uint64_t authorizationGeneration_=0;
    std::weak_ptr<preferences::WorkspaceModel> preferences_;
    std::weak_ptr<PublicationService> publication_;
    std::map<std::string,std::uint64_t,std::less<>> generations_;
    std::set<std::string,std::less<>> managed_;
    bool active_=true;
};
}
