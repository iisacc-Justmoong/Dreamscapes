#pragma once
#include "NativeBufferClient.h"
#include "NativePublishingAccounts.h"
#include "NativePublishWorkspace.h"
#include <iiSDKCore>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace dreamscapes::publishing {
// Owns a device-local Buffer session and coordinates workers. The transport,
// secure store, browser, event loop and public app registration are injected.
// Only explicit user actions can open the browser, refresh channels or queue a
// post. A durable pending marker prevents replay after a crash or lost response.
class BufferIntegration final : public std::enable_shared_from_this<BufferIntegration> {
  public:
    using Submit=PublishingAccounts::Submit;
    using Read=PublishingAccounts::ReadGrant;
    using Write=PublishingAccounts::WriteGrant;
    using Open=PublishingAccounts::OpenUrl;
    static std::shared_ptr<BufferIntegration> create(ii::runtime::EventLoop &,Submit,
        std::shared_ptr<preferences::WorkspaceModel>,std::shared_ptr<WorkspaceModel>,Read,Write,Open,
        BufferClientConfig,std::shared_ptr<iiSocialIntegration::Transport> = {});
    ~BufferIntegration();
    void close();
  private:
    BufferIntegration(ii::runtime::EventLoop &,Submit,std::shared_ptr<preferences::WorkspaceModel>,
        std::shared_ptr<WorkspaceModel>,Read,Write,Open,BufferClientConfig,std::shared_ptr<iiSocialIntegration::Transport>);
    void start();
    void status(std::string,bool);
    void project();
    [[nodiscard]] ii::core::Result<void> begin();
    [[nodiscard]] ii::core::Result<void> finish(std::string);
    [[nodiscard]] ii::core::Result<void> organizations();
    [[nodiscard]] ii::core::Result<void> chooseOrganization(int);
    [[nodiscard]] ii::core::Result<void> chooseChannel(int);
    [[nodiscard]] ii::core::Result<void> acknowledge();
    [[nodiscard]] ii::core::Result<void> disconnect();
    [[nodiscard]] ii::core::Result<void> submitPost(std::string,iiSocialIntegration::PublicationPlan,std::shared_ptr<const void>);
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    Submit submit_;
    std::weak_ptr<preferences::WorkspaceModel> preferences_;
    std::weak_ptr<WorkspaceModel> workspace_;
    Read read_;Write write_;Open open_;
    BufferClientConfig config_;
    std::shared_ptr<iiSocialIntegration::Transport> transport_;
    std::optional<BufferAuthorization> pending_;
    std::optional<BufferGrant> grant_;
    std::vector<BufferOrganization> organizations_;
    std::vector<BufferChannel> channels_;
    std::string organizationId_,channelId_,message_;
    std::uint64_t generation_=0;
    bool active_=true,busy_=false,unknown_=false;
};
}
