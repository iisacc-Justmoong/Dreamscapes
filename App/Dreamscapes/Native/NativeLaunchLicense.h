#pragma once
#include <iiSDKCore>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace dreamscapes::native {
struct LicenseDecision final {
    bool connected=false,licensed=false;
    std::string code,subject;
    // A local trial is an explicit, time-limited grant even when Society is
    // offline. Definitive paid denials must not fall back to a local trial.
    bool trial=false,definitiveDenial=false;
    std::int64_t expiresAt=0;
    // For account trials this may be later than the signed verification lease.
    std::int64_t trialEndsAt=0;
    // Negative means that no verified remaining-day count is available.
    std::int64_t trialDaysRemaining=-1;
};
// The caller chooses whether a failed launch check blocks navigation or keeps
// the existing workspace available without write authority. This does not
// infer a grant, create a trial, or change the probe's lifetime.
enum class LicenseFailureMode { block, viewOnly };
class LicenseProbe {
  public:
    using Completion=std::function<void(LicenseDecision)>;
    virtual ~LicenseProbe()=default;
    virtual ii::core::Result<void> start(Completion)=0;
    virtual void stop() noexcept=0;
};

// Completion is always marshalled to the owner event loop, including a
// synchronous probe. Blocking sessions retain their first decision; view-only
// sessions retain the probe and admit later decisions until explicitly closed.
class LaunchLicense final : public std::enable_shared_from_this<LaunchLicense> {
  public:
    static std::shared_ptr<LaunchLicense> create(ii::runtime::EventLoop &,std::shared_ptr<LicenseProbe>,
                                                  LicenseFailureMode=LicenseFailureMode::block);
    // The disabled path does not even construct a probe or create a false grant.
    static std::shared_ptr<LaunchLicense> createIfEnabled(ii::runtime::EventLoop &,bool,
        const std::function<std::shared_ptr<LicenseProbe>()> &,LicenseFailureMode=LicenseFailureMode::block);
    static std::shared_ptr<LaunchLicense> createForApplication(ii::runtime::EventLoop &,
        const std::function<std::shared_ptr<LicenseProbe>()> &);
    ~LaunchLicense();
    [[nodiscard]] ii::core::Result<void> start();
    void close();
    // In view-only mode this starts true and becomes false only for a grant.
    // The observable is owned and published on the session's owner thread.
    ii::core::Observable<bool> checking{false},decided{false},connected{false},licensed{false},gateVisible{false},restricted{false};
    ii::core::Observable<std::string> code,subject;
    // Published on the owner thread; never extends the signed trial grant.
    ii::core::Observable<std::int64_t> trialEndsAt{0},trialDaysRemaining{-1};
    [[nodiscard]] bool usesViewOnlyMode() const noexcept {return mode_==LicenseFailureMode::viewOnly;}
  private:
    struct Bridge;
    LaunchLicense(ii::runtime::EventLoop::Sender,std::shared_ptr<LicenseProbe>,LicenseFailureMode);
    void complete(LicenseDecision);
    void deliver();
    void retireBridge() noexcept;
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    std::shared_ptr<LicenseProbe> probe_;
    const LicenseFailureMode mode_;
    std::shared_ptr<Bridge> bridge_;
    ii::runtime::TaskToken wake_,deadline_;
    bool active_=true,started_=false,decisionMade_=false;
};
}
