#pragma once
#include "NativePublishingVerification.h"
#include <iiSocialIntegration>
#include <iiSDKCore>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stop_token>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace dreamscapes::publishing {
// This is the product's approved route, independent of whether the SDK has
// an adapter. A manual route never authorizes an API request.
[[nodiscard]] bool automaticPublishingAllowed(std::string_view provider) noexcept;
// Returns an official destination for explicit, user-completed publishing.
// An empty value means that the provider is not in the product catalogue.
[[nodiscard]] std::string_view manualPublishingUrl(std::string_view provider) noexcept;
struct ManualPublishingIntent final {std::string url;bool includesText=false;};
// A single reviewed post's caption, link and tags; multiple posts are not
// collapsed into one. The value may be copied only after a user action.
[[nodiscard]] std::optional<std::string> manualPublishingCaption(const iiSocialIntegration::PublicationPlan &);
// Generate only documented, user-initiated web intents. A multi-part or
// oversized draft is never silently truncated into a single destination post.
[[nodiscard]] ManualPublishingIntent manualPublishingIntent(std::string_view provider,const iiSocialIntegration::PublicationPlan &);
struct PublicationRequest final {
    std::string id;
    iiSocialIntegration::PublicationPlan plan;
};
struct PublicationOutcome final {
    std::string id,postId,message;
    std::size_t completed=0;
    // Canceled results remain distinct from failures requiring attention.
    bool published=false,needsReconciliation=false,canceled=false;
};

// Account grants stay in this native session and never enter view properties.
class PublicationService final : public std::enable_shared_from_this<PublicationService> {
  public:
    using Submit=std::function<bool(ii::runtime::Task)>;
    static std::shared_ptr<PublicationService> create(ii::runtime::EventLoop &,Submit,
        std::shared_ptr<iiSocialIntegration::Transport> transport={});
    ~PublicationService();
    [[nodiscard]] ii::core::Result<void> configure(std::string,iiSocialIntegration::Account);
    // Remove a local grant; work already handed to a publisher keeps its copy.
    [[nodiscard]] ii::core::Result<void> forget(std::string_view);
    [[nodiscard]] bool hasAccount(std::string_view) const;
    // A verification is a read-only, asynchronous snapshot. Replacing or
    // removing a grant cancels the check and invalidates its eventual result.
    [[nodiscard]] ii::core::Result<void> verify(std::string_view);
    [[nodiscard]] PublishingVerification verification(std::string_view) const;
    // An ambiguous result must be reconciled on the provider before another
    // request can target it. Acknowledgement records an explicit user action.
    [[nodiscard]] bool requiresReconciliation(std::string_view) const;
    [[nodiscard]] ii::core::Result<void> acknowledgeReconciliation(std::string_view);
    [[nodiscard]] ii::core::Result<void> submit(std::vector<PublicationRequest>,std::shared_ptr<const void> mediaLease);
    void close();
    ii::core::Observable<bool> busy{false};
    ii::core::Observable<std::string> status;
    ii::core::Observable<std::uint64_t> accountsRevision{0};
    ii::core::Observable<std::uint64_t> verificationRevision{0};
    ii::core::Observable<std::uint64_t> reconciliationRevision{0};
    ii::core::Observable<std::shared_ptr<const std::vector<PublicationOutcome>>> outcomes;
  private:
    struct Bridge;
    PublicationService(ii::runtime::EventLoop::Sender,Submit,std::shared_ptr<iiSocialIntegration::Transport>);
    void start();
    void deliver();
    [[nodiscard]] ii::core::Result<void> writable() const;
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    ii::runtime::TaskToken wake_;
    Submit submit_;
    std::shared_ptr<iiSocialIntegration::Transport> transport_;
    std::map<std::string,iiSocialIntegration::Account,std::less<>> accounts_;
    std::map<std::string,PublishingVerification,std::less<>> verifications_;
    std::map<std::string,std::uint64_t,std::less<>> verificationGenerations_;
    std::map<std::string,std::shared_ptr<std::stop_source>,std::less<>> verificationStops_;
    std::set<std::string,std::less<>> reconciliationRequired_;
    std::shared_ptr<Bridge> bridge_;
    std::shared_ptr<std::stop_source> stop_;
    bool active_=true;
};

// Retire secrets accepted by older versions before worker threads or child
// processes start. This never imports a grant or contacts a provider; it
// mutates the current process environment and is not thread-safe.
[[nodiscard]] bool clearLegacyPublicationEnvironment() noexcept;
}
