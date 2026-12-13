#include "Dreamscapes/Native/NativePaidLicense.h"
#include "Dreamscapes/Native/NativeTrialLicense.h"
#include "fixtures/LicenseTokenFixture.h"
#include <iiNetwork/Wire.h>
#include <iiLicenseManager/TrialManager.h>
#include <chrono>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <thread>

using namespace dreamscapes::native;
using namespace ii::network::wire;
using namespace std::chrono_literals;
constexpr std::int64_t jan2=1735776000,jan3=1735862400;
void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}

std::string sign(const Object& payload) {
    using namespace dreamscapes_license_fixture;
    const auto body=dreamscapes_license_fixture::base64(R"({"alg":"EdDSA","kid":"dreamscapes-fixture","typ":"IISACC-LICENSE-VERIFY"})")+
        "."+dreamscapes_license_fixture::base64(json(Value(payload)));
    auto privateKey=key();std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    check(context && EVP_DigestSignInit(context.get(),nullptr,nullptr,nullptr,privateKey.get())==1,"fixture signing unavailable");
    std::string signature(64,'\0');size_t size=signature.size();
    check(EVP_DigestSign(context.get(),reinterpret_cast<unsigned char*>(signature.data()),&size,
        reinterpret_cast<const unsigned char*>(body.data()),body.size())==1,"fixture signing failed");
    return body+"."+dreamscapes_license_fixture::base64(signature);
}
Object payload(std::string decision="licensed",std::string reason="none",std::string type="annual",
               std::string paid="2025-01-03T00:00:00.000Z",std::string statusReason={}) {
    Value license=decision=="not_owned" ? Value{} : Value(Object{
        {"license_type",Value(type)},{"license_scope",Value("1.x")},{"paid_through",Value(paid)},
        {"status_reason",statusReason.empty()?Value{}:Value(statusReason)}});
    return {{"v",Value(2)},{"iss",Value("https://iisacc.com")},{"aud",Value("society")},
        {"productId",Value("dreamscapes")},{"deviceId",Value(std::string(64,'a'))},
        {"edition",Value("direct")},{"appVersion",Value("1.2.3")},{"decision",Value(decision)},
        {"restrictedReason",Value(reason)},{"license",std::move(license)},
        {"verifiedAt",Value("2025-01-01T00:00:00.000Z")},{"validUntil",Value("2025-01-08T00:00:00.000Z")}};
}
class FakePaid final : public LicenseProbe {
  public:
    ii::core::Result<void> start(Completion value) override {completion=std::move(value);return {};}
    void stop() noexcept override {completion={};}
    Completion completion;
};
void pump(ii::runtime::EventLoop& loop,int millis=100) {
    const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(millis);
    while(std::chrono::steady_clock::now()<end) {(void)loop.poll();std::this_thread::sleep_for(1ms);}
    (void)loop.poll();
}
int main() {try {
    const auto keys=std::vector<iisacc::licensing::owned::TrustedKey>{{"dreamscapes-fixture",dreamscapes_license_fixture::publicKey()}};
    auto verify=[&](const Object& p,std::int64_t now=jan2,std::string device=std::string(64,'a'),
                    std::string edition="direct",std::string version="1.2.3",std::string subject="owner") {
        return verifyPaidLicense(sign(p),device,edition,version,now,keys,subject);
    };
    auto valid=verify(payload());
    auto explicitValid=verify(payload(),jan2);
    check(explicitValid.state==valid.state && explicitValid.expiresAt==valid.expiresAt,
          "the default verification time differed from the explicit fixture time");
    check(valid.state==PaidLicenseState::granted && valid.expiresAt==jan3,"annual deadline was not bound to paid-through");
    check(verify(payload(),jan3).state==PaidLicenseState::restricted,"annual access survived its exact deadline");
    auto trialPayload=payload("not_owned","not_owned");
    trialPayload["accountSubject"]=Value("owner");
    trialPayload["accountTrial"]=Value(Object{{"majorVersion",Value(1)},
        {"expiresAt",Value("2025-01-03T00:00:00.000Z")},{"closed",Value(false)}});
    check(verify(payload("not_owned","not_owned")).state==PaidLicenseState::unavailable,"unsigned trial state was accepted");
    check(verify(trialPayload).state==PaidLicenseState::trial && verify(trialPayload).expiresAt==jan3,
          "signed account trial was not granted to its owner");
    check(verify(trialPayload).trialEndsAt==jan3,"the trial deadline was not retained separately from the proof lease");
    check(verify(trialPayload,jan3).state==PaidLicenseState::restricted,"account trial survived its exact deadline");
    check(verify(trialPayload,jan2,std::string(64,'a'),"direct","1.2.3","other").state==PaidLicenseState::unavailable,
          "another account accepted the trial");
    check(verify(trialPayload,jan2,std::string(64,'b')).state==PaidLicenseState::unavailable,
          "a different device accepted a replayed trial token");
    auto closedTrial=trialPayload;
    closedTrial["accountTrial"]=Value(Object{{"majorVersion",Value(1)},
        {"expiresAt",Value("2025-01-03T00:00:00.000Z")},{"closed",Value(true)}});
    check(verify(closedTrial).state==PaidLicenseState::restricted,"a closed account trial was accepted");
    check(verify(payload("expired","annual_expired")).state==PaidLicenseState::restricted,"signed expiry was not restrictive");
    check(verify(payload("licensed","major_not_covered")).state==PaidLicenseState::restricted,"wrong major was granted");
    check(verify(payload("licensed","none","one_time")).state==PaidLicenseState::granted,"Lifetime access rejected");
    check(verify(payload("licensed","none","annual","2025-01-01T12:00:00.000Z","past_due")).state==PaidLicenseState::granted,
          "signed past-due dunning was not honored");
    check(verify(payload(),jan2,std::string(64,'b')).state==PaidLicenseState::unavailable,"foreign device accepted");
    check(verify(payload(),jan2,std::string(64,'a'),"store").state==PaidLicenseState::unavailable,"wrong edition accepted");
    auto tampered=sign(payload());tampered[tampered.find('.')+5]^=1;
    check(verifyPaidLicense(tampered,std::string(64,'a'),"direct","1.2.3",jan2,keys).state==PaidLicenseState::unavailable,
          "tampered verification accepted");

    ii::runtime::EventLoop loop;std::optional<std::string> stored;std::int64_t now=1'800'000'000;
    iisacc::accounts::native::SessionPersistence persistence;
    persistence.read=[&] {return stored ? iisacc::accounts::native::SecretResult{
        iisacc::accounts::native::SecretResult::Status::found,*stored} : iisacc::accounts::native::SecretResult{};};
    persistence.write=[&](std::string_view value) {stored=std::string(value);return true;};
    auto worker=[](ii::runtime::Task task) {task();return true;};
    auto clock=[&] {return now;};
    auto paid=std::make_shared<FakePaid>();
    auto factory=[paid](std::optional<iisacc::accounts::native::SocietyTrialEvidence>) {return paid;};
    auto combined=trialAndPaidLicenseProbe(loop,worker,factory,1,persistence,clock);
    auto session=LaunchLicense::create(loop,combined,LicenseFailureMode::viewOnly);
    check(bool(session->start()),"combined license did not start");pump(loop);
    check(session->restricted.get(),"trial bypassed the initial paid-license check");
    check(!session->decided.get() && session->checking.get(),"pending license was reported as expired before verification completed");
    paid->completion({false,false,"society_unavailable",{}});pump(loop);
    check(!session->licensed.get() && session->restricted.get() && !stored,
          "a fresh offline device created an unverified local trial");
    paid->completion({true,false,"trial_active","owner",true,false,now+30*86400,now+30*86400});pump(loop);
    check(session->licensed.get() && !session->restricted.get() && session->code.get()=="trial_active" &&
          session->trialDaysRemaining.get()==30 && session->trialEndsAt.get()==now+30*86400,
          "the verified account trial did not grant editing");
    now+=86400;pump(loop,1200);
    check(session->trialDaysRemaining.get()==29,"the displayed trial days did not update during the session");
    now+=29*86400-1;pump(loop,1200);
    check(session->trialDaysRemaining.get()==1 && session->licensed.get(),"a partial day was not rounded up");
    now+=1;pump(loop,1200);
    check(!session->licensed.get() && session->restricted.get() && session->code.get()=="trial_expired" &&
          session->trialDaysRemaining.get()==-1 && session->trialEndsAt.get()==0,
          "trial remained active at its 30-day deadline");
    paid->completion({true,true,"licensed","owner",false,false,now+60});pump(loop);
    check(session->licensed.get() && !session->restricted.get(),"paid renewal did not restore editing");
    now+=60;pump(loop,1200);
    check(!session->licensed.get() && session->restricted.get(),"expired annual grant remained writable");
    paid->completion({true,true,"licensed","owner",false,false,now+60});pump(loop);
    check(session->licensed.get(),"a later renewal did not restore editing");
    session->close();
    auto nextPaid=std::make_shared<FakePaid>();
    auto nextFactory=[nextPaid](std::optional<iisacc::accounts::native::SocietyTrialEvidence>) {return nextPaid;};
    auto next=LaunchLicense::create(loop,trialAndPaidLicenseProbe(loop,worker,nextFactory,1,persistence,clock),LicenseFailureMode::viewOnly);
    check(bool(next->start()),"second license session failed");
    pump(loop);nextPaid->completion({false,false,"society_unavailable",{}});pump(loop);
    check(next->restricted.get(),"an expired trial restarted on relaunch");next->close();

    // A definitive paid expiry must consume the local trial even on a fresh
    // installation; an unavailable daemon on the next launch cannot undo it.
    ii::runtime::EventLoop denialLoop;std::optional<std::string> denialRecord;
    iisacc::accounts::native::SessionPersistence denialStore;
    denialStore.read=[&] {return denialRecord ? iisacc::accounts::native::SecretResult{
        iisacc::accounts::native::SecretResult::Status::found,*denialRecord} : iisacc::accounts::native::SecretResult{};};
    denialStore.write=[&](std::string_view value) {denialRecord=std::string(value);return true;};
    auto expiredPaid=std::make_shared<FakePaid>();
    auto expiredFactory=[expiredPaid](std::optional<iisacc::accounts::native::SocietyTrialEvidence>) {return expiredPaid;};
    auto expired=LaunchLicense::create(denialLoop,
        trialAndPaidLicenseProbe(denialLoop,worker,expiredFactory,1,denialStore,clock),LicenseFailureMode::viewOnly);
    check(bool(expired->start()),"expired paid session did not start");pump(denialLoop);
    expiredPaid->completion({true,false,"annual_expired",{},false,true});pump(denialLoop);
    check(expired->restricted.get() && !expired->licensed.get(),"expired annual license fell back to a fresh trial");
    expired->close();
    auto offlinePaid=std::make_shared<FakePaid>();
    auto offlineFactory=[offlinePaid](std::optional<iisacc::accounts::native::SocietyTrialEvidence>) {return offlinePaid;};
    auto offline=LaunchLicense::create(denialLoop,
        trialAndPaidLicenseProbe(denialLoop,worker,offlineFactory,1,denialStore,clock),LicenseFailureMode::viewOnly);
    check(bool(offline->start()),"offline session after expiry did not start");pump(denialLoop);
    offlinePaid->completion({false,false,"society_unavailable",{}});pump(denialLoop);
    check(offline->restricted.get(),"offline relaunch restored a trial after a definitive paid expiry");offline->close();

    ii::runtime::EventLoop graceLoop;std::optional<std::string> graceRecord;
    iisacc::accounts::native::SessionPersistence graceStore;
    graceStore.read=[&] {return graceRecord ? iisacc::accounts::native::SecretResult{
        iisacc::accounts::native::SecretResult::Status::found,*graceRecord} : iisacc::accounts::native::SecretResult{};};
    graceStore.write=[&](std::string_view value) {graceRecord=std::string(value);return true;};
    auto gracePaid=std::make_shared<FakePaid>();
    auto graceFactory=[gracePaid](std::optional<iisacc::accounts::native::SocietyTrialEvidence>) {return gracePaid;};
    auto grace=LaunchLicense::create(graceLoop,
        trialAndPaidLicenseProbe(graceLoop,worker,graceFactory,1,graceStore,clock),LicenseFailureMode::viewOnly);
    check(bool(grace->start()),"trial verification grace did not start");pump(graceLoop);
    const auto trialEnds=now+30*86400;
    gracePaid->completion({true,false,"trial_active","owner",true,false,now+7*86400,trialEnds});pump(graceLoop);
    check(grace->trialDaysRemaining.get()==30,"trial days were calculated from the shorter proof lease");
    now+=7*86400;pump(graceLoop,1200);
    check(grace->restricted.get() && grace->code.get()=="grace_exhausted",
          "the seven-day proof lease was confused with the thirty-day trial deadline");
    gracePaid->completion({true,false,"trial_active","owner",true,false,now+7*86400,trialEnds});pump(graceLoop);
    check(grace->licensed.get(),"fresh proof did not restore the still-active account trial");grace->close();

    // The first account imports an existing local trial. Once bound, that
    // evidence cannot be presented as an unbound record for another account.
    ii::runtime::EventLoop migrationLoop;std::optional<std::string> migrationRecord;
    iisacc::accounts::native::SessionPersistence migrationStore;
    migrationStore.read=[&] {return migrationRecord ? iisacc::accounts::native::SecretResult{
        iisacc::accounts::native::SecretResult::Status::found,*migrationRecord} : iisacc::accounts::native::SecretResult{};};
    migrationStore.write=[&](std::string_view value) {migrationRecord=std::string(value);return true;};
    { iisacc::licensing::native::TrialManager legacy(migrationLoop,"dreamscapes",1,migrationStore,clock);
      check(legacy.start(),"legacy trial fixture could not start"); }
    auto migratingPaid=std::make_shared<FakePaid>();
    std::optional<iisacc::accounts::native::SocietyTrialEvidence> evidence;
    auto migratingFactory=[&](auto value) {evidence=std::move(value);return migratingPaid;};
    auto migrating=LaunchLicense::create(migrationLoop,
        trialAndPaidLicenseProbe(migrationLoop,worker,migratingFactory,1,migrationStore,clock),LicenseFailureMode::viewOnly);
    check(bool(migrating->start()),"legacy migration did not start");pump(migrationLoop);
    check(evidence && evidence->subject.empty(),"legacy trial evidence was not submitted");
    migratingPaid->completion({true,false,"trial_active","owner",true,false,now+60});pump(migrationLoop);
    check(evidence && evidence->subject=="owner" && migrating->restricted.get(),
          "legacy evidence was not bound before the signed trial was reused");
    migratingPaid->completion({true,false,"trial_active","owner",true,false,now+60});pump(migrationLoop);
    check(migrating->licensed.get(),"bound account trial was not granted");
    migratingPaid->completion({true,false,"verification_pending","other"});pump(migrationLoop);
    check(migrating->restricted.get(),"a previous account retained its trial during an account switch");
    migrating->close();

    ii::runtime::EventLoop queuedLoop;auto queuedProbe=std::make_shared<FakePaid>();
    auto queued=LaunchLicense::create(queuedLoop,queuedProbe,LicenseFailureMode::viewOnly);
    check(bool(queued->start()),"queued license failed to start");
    queuedProbe->completion({false,false,"pending",{}});
    queuedProbe->completion({false,false,"trial_active",{},true});
    (void)queuedLoop.poll();
    check(queued->licensed.get() && !queued->restricted.get(),"a newer trial decision was lost before delivery");queued->close();
} catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}}
