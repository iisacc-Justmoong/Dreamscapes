#include "NativeSocietyLicense.h"
#include "NativePaidLicense.h"
#include <iiAccountManager/SocietySession.h>
#include <chrono>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <appmodel.h>
#endif

namespace dreamscapes::native {
namespace {
using ii::core::ErrorCode;
using namespace iisacc::accounts::native;
std::string currentEdition() {
#if defined(_WIN32)
    UINT32 length=0;
    return GetCurrentPackageFullName(&length,nullptr)==ERROR_INSUFFICIENT_BUFFER ? "store" : "direct";
#else
    return "direct";
#endif
}
std::int64_t wallTime() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
class SocietyProbe final : public LicenseProbe,public std::enable_shared_from_this<SocietyProbe> {
    struct DeviceMailbox final {
        std::mutex mutex;
        std::optional<AppDevice> device;
        ii::runtime::EventLoop::Sender sender;
        ii::runtime::TaskToken wake;
        bool ready=false,closed=false;
    };
  public:
    SocietyProbe(ii::runtime::EventLoop &loop,std::function<bool(ii::runtime::Task)> worker,std::string version,
        std::optional<SocietyTrialEvidence> trialEvidence)
        :loop_(loop),sender_(loop.sender()),worker_(std::move(worker)),version_(std::move(version)),
         trialEvidence_(std::move(trialEvidence)) {
        if (!worker_ || version_.empty()) throw std::invalid_argument("Society license requires a worker and version");
    }
    ii::core::Result<void> start(Completion completion) override {
        if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Society license requires its owner thread");
        if (started_ || !completion) return ii::core::fail(ErrorCode::invalid_argument,"Society license check is unavailable");
        started_=true;active_=true;completion_=std::move(completion);
        const std::weak_ptr<SocietyProbe> weak=shared_from_this();const auto version=version_;
        auto admitted=sender_.on_signal([weak] {if (auto self=weak.lock()) self->deliverDevice();});
        if (!admitted) return ii::core::fail(ErrorCode::busy,"Cannot receive device identity");
        wake_=admitted.token;mailbox_=std::make_shared<DeviceMailbox>();mailbox_->sender=sender_;mailbox_->wake=wake_;
        auto detect=[mailbox=mailbox_,version] {
            {std::lock_guard lock(mailbox->mutex);if (mailbox->closed || mailbox->ready) return;}
            std::optional<AppDevice> device;
            try {device=detected_device("com.iisacc.dreamscapes",version,"");} catch (...) {}
            {
                std::lock_guard lock(mailbox->mutex);
                if (mailbox->closed || mailbox->ready) return;
                mailbox->device=std::move(device);mailbox->ready=true;
            }
            (void)mailbox->sender.signal(mailbox->wake,ii::runtime::Clock::now());
        };
#if defined(__APPLE__) && TARGET_OS_IPHONE
        // UIKit device queries require the main thread; the SDK request itself
        // still performs IPC asynchronously.
        if (!sender_.post(std::move(detect))) return ii::core::fail(ErrorCode::failed,"Cannot schedule device detection");
#else
        if (!worker_(std::move(detect))) return ii::core::fail(ErrorCode::busy,"Cannot schedule device detection");
#endif
        return {};
    }
    void stop() noexcept override {
        active_=false;completion_={};
        retireMailbox();
        if (session_) {
            session_->changed={};
            try {session_->cancel();session_.reset();} catch (...) {session_.reset();}
        }
    }
    ~SocietyProbe() override {stop();}
  private:
    void retireMailbox() noexcept {
        try {if (mailbox_) {std::lock_guard lock(mailbox_->mutex);mailbox_->closed=true;mailbox_->device.reset();}}
        catch (...) {}
        (void)sender_.cancel(wake_);
    }
    void deliverDevice() {
        if (!active_ || !mailbox_) return;
        std::optional<AppDevice> device;
        {std::lock_guard lock(mailbox_->mutex);if (!mailbox_->ready) return;device=std::move(mailbox_->device);}
        retireMailbox();deviceReady(std::move(device));
    }
    void finish(LicenseDecision result) {
        if (!active_) return;
        auto callback=completion_;if (callback) callback(std::move(result));
    }
    void deviceReady(std::optional<AppDevice> device) {
        if (!active_) return;
        if (!device || device->id.size()!=64) {finish({false,false,"device_identity_unavailable",{}});return;}
        try {
            deviceId_=device->id;edition_=currentEdition();
            session_=std::make_unique<SocietySession>(loop_,SocietySessionOptions{
                .product_id="dreamscapes",.device=std::move(*device),.edition=edition_,.app_version=version_,
                .account_trial=true,.trial_evidence=trialEvidence_});
            const std::weak_ptr<SocietyProbe> weak=shared_from_this();
            session_->changed=[weak](SocietySessionSnapshot value) {
                if (auto self=weak.lock();self && !value.checking) self->project(std::move(value));
            };
            session_->refresh(false);
        } catch (...) {finish({false,false,"society_unavailable",{}});}
    }
    void project(SocietySessionSnapshot value) {
        if (value.code=="society_account_required" || value.code=="sign_in_required") {
            finish({false,false,value.code,{}});return;
        }
        const auto checked=verifyPaidLicense(value.local_token,deviceId_,edition_,version_,wallTime(),
            iisacc::licensing::owned::trusted_keys(),value.subject);
        if (checked.state==PaidLicenseState::restricted) {
            finish({value.connected,false,checked.code,std::move(value.subject),false,true,checked.expiresAt});return;
        }
        if (checked.state==PaidLicenseState::notOwned) {
            finish({value.connected,false,checked.code,std::move(value.subject),false,false,checked.expiresAt});return;
        }
        if (checked.state==PaidLicenseState::trial && value.connected &&
            (value.license_state=="verified" || value.license_state=="grace") &&
            value.restricted_reason=="not_owned") {
            finish({true,false,"trial_active",checked.subject,true,false,checked.expiresAt,checked.trialEndsAt});return;
        }
        if (checked.state==PaidLicenseState::granted && value.connected && !value.restricted &&
            (value.license_state=="verified" || value.license_state=="grace")) {
            finish({true,true,"licensed",std::move(value.subject),false,false,checked.expiresAt});return;
        }
        finish({value.connected,false,value.restricted ? value.restricted_reason :
            (value.code.empty()?"verification_unavailable":value.code),value.connected?std::move(value.subject):std::string{}});
    }
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop &loop_;
    ii::runtime::EventLoop::Sender sender_;
    std::function<bool(ii::runtime::Task)> worker_;
    std::string version_,deviceId_,edition_;
    std::optional<SocietyTrialEvidence> trialEvidence_;
    Completion completion_;
    std::shared_ptr<DeviceMailbox> mailbox_;
    ii::runtime::TaskToken wake_;
    std::unique_ptr<SocietySession> session_;
    bool started_=false,active_=false;
};
}
std::shared_ptr<LicenseProbe> societyLicenseProbe(ii::runtime::EventLoop &loop,
    std::function<bool(ii::runtime::Task)> worker,std::string version,
    std::optional<SocietyTrialEvidence> trialEvidence) {
    return std::make_shared<SocietyProbe>(loop,std::move(worker),std::move(version),std::move(trialEvidence));
}
}
