#pragma once
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include <iiGUI>
#include <iiSDKCore>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

namespace dreamscapes::publishing {
// Copies a captured media lease to a user-selected directory on a worker.
// Files are created exclusively; partial completion is reported explicitly.
// This service never opens a platform or claims that a post was published.
class ManualPublishing final : public std::enable_shared_from_this<ManualPublishing> {
  public:
    using Submit=std::function<bool(ii::runtime::Task)>;
    using Picker=std::function<ii::core::Result<void>(ii::gui::FileDialogOptions,ii::gui::FileDialogCompletion)>;
    static std::shared_ptr<ManualPublishing> create(ii::runtime::EventLoop &,Submit,std::shared_ptr<native::DocumentSession>);
    ~ManualPublishing();
    void setPicker(Picker);
    [[nodiscard]] ii::core::Result<void> save(std::vector<std::filesystem::path>,std::shared_ptr<const void> lease);
    void close();
    ii::core::Observable<bool> available{false},busy{false};
    ii::core::Observable<std::string> status;
  private:
    struct Bridge;
    ManualPublishing(ii::runtime::EventLoop::Sender,Submit,std::shared_ptr<native::DocumentSession>);
    void start();
    void picked(std::uint64_t,std::vector<std::filesystem::path>,std::shared_ptr<const void>,ii::core::Result<ii::gui::FileDialogSelection>);
    void deliver();
    void finish(std::string);
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    ii::runtime::TaskToken wake_;
    Submit submit_;
    Picker picker_;
    std::shared_ptr<native::DocumentSession> document_;
    std::shared_ptr<Bridge> bridge_;
    std::shared_ptr<std::atomic_bool> canceled_;
    ii::core::ObservableSubscription access_;
    std::uint64_t generation_=0;
    bool active_=true,pending_=false;
};
}
