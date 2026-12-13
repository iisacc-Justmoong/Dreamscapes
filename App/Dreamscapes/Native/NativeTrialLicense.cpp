#include "NativeTrialLicense.h"
#include <iiLicenseManager/TrialManager.h>
#include <chrono>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace dreamscapes::native {
namespace {
using namespace iisacc::licensing::native;
using namespace iisacc::accounts::native;

// The worker owns the SDK manager and serializes access to the legacy record.
// It never creates a new local trial; only the account server can start one.
struct TrialWorker final {
    TrialWorker(ii::runtime::EventLoop& loop,int major,SessionPersistence store,
                std::function<std::int64_t()> clock)
        :loop(loop),major(major),store(std::move(store)),clock(std::move(clock)) {}
    TrialSnapshot read() {
        std::lock_guard lock(mutex);
        ensureManager();
        return manager->snapshot();
    }
    TrialSnapshot bind(const std::string& subject) {
        std::lock_guard lock(mutex);
        ensureManager();
        auto state=manager->snapshot();
        if (state.available && state.expires_at>0 && state.subject.empty() && !manager->bind_account(subject)) {
            state.available=false;state.error="trial_storage_unavailable";return state;
        }
        return manager->snapshot();
    }
    void ensureManager() {
        if (!manager) manager=std::make_unique<TrialManager>(loop,"dreamscapes",major,store,clock);
    }
    ii::runtime::EventLoop& loop;
    int major;
    SessionPersistence store;
    std::function<std::int64_t()> clock;
    std::mutex mutex;
    std::unique_ptr<TrialManager> manager;
};

// Runs on the owner loop. The injected probe authenticates the account and
// verifies the signed decision; a local record is passed only for migration.
class TrialAndPaidProbe final : public LicenseProbe,public std::enable_shared_from_this<TrialAndPaidProbe> {
  public:
    TrialAndPaidProbe(ii::runtime::EventLoop& loop,std::function<bool(ii::runtime::Task)> worker,
        AccountLicenseProbeFactory paidFactory,int major,SessionPersistence store,std::function<std::int64_t()> clock)
        :sender_(loop.sender()),worker_(std::move(worker)),paidFactory_(std::move(paidFactory)),
         clock_(std::move(clock)),trialWorker_(std::make_shared<TrialWorker>(loop,major,std::move(store),clock_)) {
        if (!worker_ || !paidFactory_ || !clock_ || !trialWorker_->store.read || !trialWorker_->store.write || major<0)
            throw std::invalid_argument("Invalid Dreamscapes license dependencies");
    }
    ii::core::Result<void> start(Completion completion) override {
        if (active_ || !completion) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"License probe already started");
        active_=true;completion_=std::move(completion);highWater_=clock_();
        requestLegacy();tick();
        return {};
    }
    void stop() noexcept override {
        active_=false;completion_={};(void)timer_.cancel();
        if (paidProbe_) paidProbe_->stop();
    }
    ~TrialAndPaidProbe() override {stop();}
  private:
    void requestLegacy() {
        auto state=trialWorker_;auto sender=sender_;const std::weak_ptr<TrialAndPaidProbe> weak=shared_from_this();
        const bool admitted=worker_([state,sender,weak] {
            TrialSnapshot result;
            try {result=state->read();}
            catch (...) {result.available=false;result.error="trial_storage_unavailable";}
            (void)sender.post([weak,result=std::move(result)]() mutable {
                if (auto self=weak.lock();self && self->active_) self->receiveLegacy(std::move(result));
            });
        });
        if (!admitted) receiveLegacy(TrialSnapshot{.available=false,.error="trial_storage_unavailable"});
    }
    void receiveLegacy(TrialSnapshot value) {
        legacy_=std::move(value);
        if (paidProbe_) {paidProbe_->stop();paidProbe_.reset();}
        paidReady_=false;
        std::optional<SocietyTrialEvidence> evidence;
        if (legacy_.available && legacy_.expires_at>0)
            evidence=SocietyTrialEvidence{legacy_.expires_at,legacy_.closed,legacy_.subject};
        try {
            paidProbe_=paidFactory_(std::move(evidence));
            if (!paidProbe_) throw std::runtime_error("Account license probe unavailable");
            const std::weak_ptr<TrialAndPaidProbe> weak=shared_from_this();
            auto source=paidProbe_;
            auto result=source->start([weak](LicenseDecision decision) {
                if (auto self=weak.lock();self && self->active_) self->receivePaid(std::move(decision));
            });
            if (!result && paidProbe_==source) receivePaid({false,false,"verification_unavailable",{}});
        } catch (...) {receivePaid({false,false,"verification_unavailable",{}});}
    }
    void bindLegacy(std::string subject) {
        // Stop the old probe before binding: its unbound evidence must never be
        // forwarded to a different account while the store write is pending.
        if (paidProbe_) {paidProbe_->stop();paidProbe_.reset();}
        paid_={};paidReady_=false;
        auto state=trialWorker_;auto sender=sender_;const std::weak_ptr<TrialAndPaidProbe> weak=shared_from_this();
        const bool admitted=worker_([state,sender,weak,subject=std::move(subject)] {
            TrialSnapshot result;
            try {result=state->bind(subject);}
            catch (...) {result.available=false;result.error="trial_storage_unavailable";}
            (void)sender.post([weak,result=std::move(result)]() mutable {
                if (auto self=weak.lock();self && self->active_) self->receiveLegacy(std::move(result));
            });
        });
        if (!admitted) receiveLegacy(TrialSnapshot{.available=false,.error="trial_storage_unavailable"});
    }
    void receivePaid(LicenseDecision value) {
        const auto now=clock_();
        if (legacy_.available && legacy_.expires_at>0 && legacy_.subject.empty() && !value.subject.empty() &&
            (value.trial || value.licensed || value.definitiveDenial)) {
            bindLegacy(value.subject);return;
        }
        paidReady_=true;
        if (!value.subject.empty() && !paid_.subject.empty() && value.subject!=paid_.subject) paid_={};
        if (value.trial && !legacy_.available) {
            paid_={false,false,legacy_.error.empty()?"trial_storage_unavailable":legacy_.error,{}};
        } else if (value.trial || value.licensed || value.definitiveDenial || value.code=="society_account_required" ||
                   value.code=="clock_suspect" || value.code=="grace_exhausted") {
            paid_=std::move(value);
        } else if (!((paid_.licensed || paid_.trial) && paid_.expiresAt>now)) {
            paid_=std::move(value);
        }
        publish();
    }
    void tick() {
        if (!active_) return;
        const auto now=clock_();
        if (now>highWater_) highWater_=now;
        if ((paid_.licensed || paid_.trial) && paid_.expiresAt>0 && now>=paid_.expiresAt) {
            const bool trial=paid_.trial;
            paid_.licensed=false;paid_.trial=false;paid_.definitiveDenial=true;
            paid_.code=trial?(paid_.trialEndsAt>0 && now>=paid_.trialEndsAt?"trial_expired":"grace_exhausted"):
                "paid_access_expired";
        }
        publish();
        const std::weak_ptr<TrialAndPaidProbe> weak=shared_from_this();
        auto next=sender_.after(std::chrono::seconds(1),[weak] {if(auto self=weak.lock())self->tick();});
        if (next) timer_=next.token;
        else {paid_={};paidReady_=true;publish();}
    }
    void publish() {
        if (!active_ || !completion_) return;
        const auto now=clock_();LicenseDecision result;
        if (now<=0 || now<highWater_) result={false,false,"clock_rollback",{}};
        else if (!paidReady_) return;
        else result=paid_;
        // The account trial deadline, not the shorter verification lease,
        // determines the displayed days. A positive partial day counts as one.
        if (result.trial && result.trialEndsAt>now && now>0) {
            const auto remaining=result.trialEndsAt-now;
            result.trialDaysRemaining=remaining/86400+(remaining%86400!=0);
        }
        if (last_ && last_->connected==result.connected && last_->licensed==result.licensed &&
            last_->trial==result.trial && last_->code==result.code && last_->subject==result.subject &&
            last_->expiresAt==result.expiresAt && last_->trialEndsAt==result.trialEndsAt &&
            last_->trialDaysRemaining==result.trialDaysRemaining &&
            last_->definitiveDenial==result.definitiveDenial) return;
        last_=result;auto callback=completion_;callback(std::move(result));
    }
    ii::runtime::EventLoop::Sender sender_;
    std::function<bool(ii::runtime::Task)> worker_;
    AccountLicenseProbeFactory paidFactory_;
    std::shared_ptr<LicenseProbe> paidProbe_;
    std::function<std::int64_t()> clock_;
    std::shared_ptr<TrialWorker> trialWorker_;
    Completion completion_;
    LicenseDecision paid_;
    TrialSnapshot legacy_{.available=false};
    std::optional<LicenseDecision> last_;
    ii::runtime::TaskToken timer_;
    std::int64_t highWater_=0;
    bool active_=false,paidReady_=false;
};
}
std::shared_ptr<LicenseProbe> trialAndPaidLicenseProbe(ii::runtime::EventLoop& loop,
    std::function<bool(ii::runtime::Task)> worker,AccountLicenseProbeFactory paidFactory,int major,
    SessionPersistence store,std::function<std::int64_t()> clock) {
    return std::make_shared<TrialAndPaidProbe>(loop,std::move(worker),std::move(paidFactory),major,std::move(store),std::move(clock));
}
}
