#include "NativePublicationService.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace dreamscapes::publishing {
using ii::core::ErrorCode;
using namespace iiSocialIntegration;
bool automaticPublishingAllowed(std::string_view provider) noexcept {
    return provider=="mastodon" || provider=="pinterest";
}
bool clearLegacyPublicationEnvironment() noexcept {
    // Older releases accepted these variables. Do not interpret them as grants,
    // and remove their secrets before an explicitly selected worker is started.
    // This composition-root operation mutates the current process environment
    // and must run before any worker thread is created.
    try {
        for (const auto &capability:capabilities()) {
            auto name=std::string("DREAMSCAPES_PUBLISH_")+capability.id+"_ACCESS_TOKEN";
            std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c) {return char(std::toupper(c));});
#if defined(_WIN32)
            if (_putenv_s(name.c_str(),"")!=0) return false;
#else
            if (unsetenv(name.c_str())!=0) return false;
#endif
        }
        return true;
    } catch (...) {return false;}
}
std::string_view manualPublishingUrl(std::string_view provider) noexcept {
    if (provider=="x") return "https://x.com/compose/post";
    if (provider=="facebook") return "https://www.facebook.com/";
    if (provider=="instagram") return "https://www.instagram.com/";
    if (provider=="threads") return "https://www.threads.net/";
    if (provider=="pinterest") return "https://www.pinterest.com/pin-builder/";
    if (provider=="tumblr") return "https://www.tumblr.com/new";
    if (provider=="mastodon") return {}; // The user's server is not a fixed website.
    if (provider=="linkedin") return "https://www.linkedin.com/feed/";
    if (provider=="youtube") return "https://studio.youtube.com/";
    if (provider=="pixiv") return "https://www.pixiv.net/";
    if (provider=="artstation") return "https://www.artstation.com/projects/new";
    return {};
}
std::optional<std::string> manualPublishingCaption(const PublicationPlan &plan) {
    if (plan.posts.size()!=1) return {};
    const auto &post=plan.posts.front().post;std::string value=post.text;
    if (!post.link.empty()) {if (!value.empty()) value+='\n';value+=post.link;}
    for (auto tag:post.tags) if (!tag.empty()) {
        if (!value.empty()) value+=' ';if (tag.front()!='#') value+='#';value+=tag;
    }
    if (value.empty()) return {};return value;
}
ManualPublishingIntent manualPublishingIntent(std::string_view provider,const PublicationPlan &plan) {
    ManualPublishingIntent result{std::string(manualPublishingUrl(provider)),false};
    if ((provider!="x" && provider!="threads") ||
        (provider=="x" && plan.platform!=Platform::X) || (provider=="threads" && plan.platform!=Platform::Threads)) return result;
    const auto caption=manualPublishingCaption(plan);if (!caption) return result;const auto &value=*caption;
    static constexpr char digits[]="0123456789ABCDEF";std::string encoded;encoded.reserve(value.size());
    for (unsigned char c:value) {
        if ((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.' || c=='~') encoded+=char(c);
        else {encoded+='%';encoded+=digits[c>>4];encoded+=digits[c&15];}
        if (encoded.size()>8000) return result;
    }
    result.url=provider=="x"?"https://x.com/intent/tweet?text=":"https://www.threads.com/intent/post?text=";
    result.url+=encoded;result.includesText=true;return result;
}
namespace {
struct WorkItem final {std::string id;PublicationPlan plan;Account account;};
PublicationOutcome failure(std::string id,std::string message) {
    PublicationOutcome result;result.id=std::move(id);result.message=std::move(message);return result;
}
std::vector<PublicationOutcome> execute(const std::vector<WorkItem> &items,Transport &transport,std::stop_token stop) {
    std::vector<PublicationOutcome> out;out.reserve(items.size());
    // Validate the whole batch before any provider is contacted.
    std::optional<std::pair<std::size_t,std::string>> invalid;
    for (std::size_t i=0;i<items.size() && !invalid;++i) {
        const auto &item=items[i];
        if (!item.plan.ready() || !item.plan.scheduledAt.empty()) {invalid={{i,"Resolve review issues before publishing"}};break;}
        if (item.plan.platform==Platform::X && !item.account.allowSelfThreadReplies &&
            std::ranges::any_of(item.plan.posts,[](const auto &post){return post.replyTo.has_value();})) {
            invalid={{i,"X reply entitlement has not been verified"}};break;
        }
        for (const auto &post:item.plan.posts) {
            auto checked=validatePost(item.plan.platform,post.post,item.account);
            if (checked.error!=Error::None) {invalid={{i,checked.message}};break;}
        }
    }
    if (invalid) {
        for (std::size_t i=0;i<items.size();++i)
            out.push_back(failure(items[i].id,i==invalid->first?invalid->second:"Not submitted; another target needs attention"));
        return out;
    }
    Context context{transport};context.stop=stop;
    for (const auto &item:items) {
        if (stop.stop_requested()) {
            auto value=failure(item.id,"Publishing was cancelled");value.canceled=true;
            out.push_back(std::move(value));continue;
        }
        try {
            auto result=publishPlan(item.plan,item.account,context);
            PublicationOutcome value;value.id=item.id;value.published=result.published();value.postId=result.result.postId;
            value.completed=result.completed.size();value.needsReconciliation=result.requiresReconciliation();
            value.canceled=result.result.error==Error::Cancelled;
            value.message=value.published?(item.id=="pinterest"?"Published · Visibility depends on Pinterest access tier":"Published"):result.result.message;
            if (value.message.empty()) value.message="Publication failed";
            out.push_back(std::move(value));
        } catch (...) {auto value=failure(item.id,"Publishing result is unknown");value.needsReconciliation=true;out.push_back(std::move(value));}
    }
    return out;
}
}
struct PublicationService::Bridge final {
    std::mutex mutex;
    std::shared_ptr<const std::vector<PublicationOutcome>> completion;
    ii::runtime::EventLoop::Sender sender;
    ii::runtime::TaskToken wake;
    bool closed=false;
};
PublicationService::PublicationService(ii::runtime::EventLoop::Sender sender,Submit submit,std::shared_ptr<Transport> transport)
    :sender_(std::move(sender)),submit_(std::move(submit)),transport_(std::move(transport)) {
    if (!submit_) throw std::invalid_argument("Publication requires a worker");
    if (!transport_) transport_=std::make_shared<CurlTransport>();
}
std::shared_ptr<PublicationService> PublicationService::create(ii::runtime::EventLoop &loop,Submit submit,std::shared_ptr<Transport> transport) {
    auto service=std::shared_ptr<PublicationService>(new PublicationService(loop.sender(),std::move(submit),std::move(transport)));
    service->start();return service;
}
void PublicationService::start() {
    const std::weak_ptr<PublicationService> weak=shared_from_this();
    const auto registered=sender_.on_signal([weak]{if (auto value=weak.lock()) value->deliver();});
    if (!registered) throw std::runtime_error("Cannot register publication completion");
    wake_=registered.token;bridge_=std::make_shared<Bridge>();bridge_->sender=sender_;bridge_->wake=wake_;
}
PublicationService::~PublicationService() {if (active_ && owner_==std::this_thread::get_id()) try {close();} catch (...) {}}
ii::core::Result<void> PublicationService::writable() const {
    if (owner_!=std::this_thread::get_id()) return ii::core::fail(ErrorCode::wrong_executor,"Publication requires its owner thread");
    if (!active_) return ii::core::fail(ErrorCode::closed,"Publication service is closed");return {};
}
ii::core::Result<void> PublicationService::configure(std::string id,Account account) {
    if (auto valid=writable();!valid) return valid;
    if (!automaticPublishingAllowed(id)) return ii::core::fail(ErrorCode::unsupported,"This platform requires manual publishing pending the user-owned app policy review");
    const auto kind=platform(id);
    if (!kind || !makePublisher(*kind)->capability().officialPublishingApi || account.accessToken.empty())
        return ii::core::fail(ErrorCode::invalid_argument,"A supported target and user grant are required");
    if (auto stop=verificationStops_.find(id);stop!=verificationStops_.end()) {stop->second->request_stop();verificationStops_.erase(stop);}
    ++verificationGenerations_[id];verifications_.erase(id);
    accounts_.insert_or_assign(std::move(id),std::move(account));
    (void)accountsRevision.set(accountsRevision.get()+1);
    (void)verificationRevision.set(verificationRevision.get()+1);return {};
}
bool PublicationService::hasAccount(std::string_view id) const {
    if (owner_!=std::this_thread::get_id() || !active_) return false;
    const auto item=accounts_.find(id);
    return item!=accounts_.end() && (!item->second.expiresAt || *item->second.expiresAt>std::chrono::system_clock::now());
}
PublishingVerification PublicationService::verification(std::string_view id) const {
    if (owner_!=std::this_thread::get_id() || !active_) return {};
    const auto found=verifications_.find(id);
    if (found!=verifications_.end()) return found->second;
    if (!automaticPublishingAllowed(id)) return {ConnectionCheck::notConnected,PublishingCheck::manualOnly,"Manual publishing · API check unavailable"};
    return {};
}
ii::core::Result<void> PublicationService::verify(std::string_view provider) {
    if (auto valid=writable();!valid) return valid;
    if (!automaticPublishingAllowed(provider)) return ii::core::fail(ErrorCode::unsupported,"This platform uses manual publishing");
    const std::string id(provider);const auto found=accounts_.find(id);
    if (found==accounts_.end()) return ii::core::fail(ErrorCode::invalid_argument,"Connect an account before checking");
    if (auto current=verifications_.find(id);current!=verifications_.end() && current->second.connection==ConnectionCheck::checking)
        return ii::core::fail(ErrorCode::busy,"A check is already running");
    auto account=found->second;const auto generation=++verificationGenerations_[id];
    auto stop=std::make_shared<std::stop_source>();verificationStops_[id]=stop;
    verifications_[id]={ConnectionCheck::checking,PublishingCheck::unknown,"Checking account and publishing permissions…"};
    (void)verificationRevision.set(verificationRevision.get()+1);
    if (!active_ || verificationGenerations_[id]!=generation)
        return ii::core::fail(ErrorCode::cancelled,"Account changed during verification");
    const auto sender=sender_;const auto transport=transport_;const std::weak_ptr<PublicationService> weak=shared_from_this();
    bool accepted=false;
    try {accepted=submit_([weak,sender,transport,stop,id,generation,account=std::move(account)] {
        auto result=verifyPublishingAccount(id,account,*transport,std::chrono::system_clock::now(),stop->get_token());
        (void)sender.post([weak,id,generation,result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self || !self->active_ || self->verificationGenerations_[id]!=generation) return;
            self->verificationStops_.erase(id);self->verifications_[id]=std::move(result);
            (void)self->verificationRevision.set(self->verificationRevision.get()+1);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {
        if (active_ && verificationGenerations_[id]==generation) {
            verificationStops_.erase(id);
            verifications_[id]={ConnectionCheck::unavailable,PublishingCheck::unknown,"Check worker unavailable · try again"};
            (void)verificationRevision.set(verificationRevision.get()+1);
        }
        return ii::core::fail(ErrorCode::failed,"Check worker unavailable");
    }
    return {};
}
bool PublicationService::requiresReconciliation(std::string_view id) const {
    return owner_==std::this_thread::get_id() && active_ && reconciliationRequired_.contains(id);
}
ii::core::Result<void> PublicationService::acknowledgeReconciliation(std::string_view id) {
    if (auto valid=writable();!valid) return valid;
    if (!reconciliationRequired_.contains(id)) return ii::core::fail(ErrorCode::invalid_argument,"No publication result needs confirmation");
    reconciliationRequired_.erase(std::string(id));(void)reconciliationRevision.set(reconciliationRevision.get()+1);return {};
}
ii::core::Result<void> PublicationService::forget(std::string_view id) {
    if (auto valid=writable();!valid) return valid;
    if (auto stop=verificationStops_.find(id);stop!=verificationStops_.end()) {stop->second->request_stop();verificationStops_.erase(stop);}
    ++verificationGenerations_[std::string(id)];verifications_.erase(std::string(id));
    if (auto item=accounts_.find(id);item!=accounts_.end()) {
        accounts_.erase(item);(void)accountsRevision.set(accountsRevision.get()+1);
    }
    (void)verificationRevision.set(verificationRevision.get()+1);
    return {};
}
ii::core::Result<void> PublicationService::submit(std::vector<PublicationRequest> requests,std::shared_ptr<const void> lease) {
    if (auto valid=writable();!valid) return valid;
    if (busy.get()) return ii::core::fail(ErrorCode::unsupported,"Publishing is already running");
    if (requests.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Select a publication target");
    std::vector<WorkItem> items;items.reserve(requests.size());
    for (auto &request:requests) {
        if (reconciliationRequired_.contains(request.id))
            return ii::core::fail(ErrorCode::unsupported,"Check the provider and confirm the previous result before retrying");
        const auto found=accounts_.find(request.id);const auto kind=platform(request.id);
        if (!automaticPublishingAllowed(request.id) || found==accounts_.end() || !kind || request.plan.platform!=*kind)
            return ii::core::fail(ErrorCode::invalid_argument,"A selected target has no account or matching plan");
        items.push_back({std::move(request.id),std::move(request.plan),found->second});
    }
    auto bridge=bridge_;auto transport=transport_;stop_=std::make_shared<std::stop_source>();auto stop=stop_;
    (void)outcomes.set({});(void)status.set("Publishing…");(void)busy.set(true);
    bool accepted=false;
    try {accepted=submit_([bridge,transport,stop,items=std::move(items),lease=std::move(lease)] {
        (void)lease;
        std::vector<PublicationOutcome> values;
        try {values=execute(items,*transport,stop->get_token());}
        catch (...) {for (const auto &item:items) {auto value=failure(item.id,"Publishing result is unknown");
            value.needsReconciliation=true;values.push_back(std::move(value));}}
        auto result=std::make_shared<const std::vector<PublicationOutcome>>(std::move(values));
        {std::lock_guard lock(bridge->mutex);if (bridge->closed) return;bridge->completion=std::move(result);}
        (void)bridge->sender.signal(bridge->wake,ii::runtime::Clock::now());
    });} catch (...) {accepted=false;}
    if (!accepted) {(void)busy.set(false);(void)status.set("Publication worker unavailable");return ii::core::fail(ErrorCode::failed,status.get());}
    return {};
}
void PublicationService::deliver() {
    if (!writable()) return;
    std::shared_ptr<const std::vector<PublicationOutcome>> completed;
    {std::lock_guard lock(bridge_->mutex);completed=std::exchange(bridge_->completion,{});}
    if (!completed) return;
    bool changed=false;
    for (const auto &result:*completed) if (result.needsReconciliation)
        changed|=reconciliationRequired_.insert(result.id).second;
    if (changed) (void)reconciliationRevision.set(reconciliationRevision.get()+1);
    const auto succeeded=std::ranges::count_if(*completed,[](const auto &item){return item.published;});
    (void)outcomes.set(completed);(void)status.set(std::to_string(succeeded)+" published · "+
        std::to_string(completed->size()-succeeded)+" need attention");(void)busy.set(false);stop_.reset();
}
void PublicationService::close() {
    if (!writable()) return;active_=false;if (stop_) stop_->request_stop();
    for (auto &[id,stop]:verificationStops_) stop->request_stop();verificationStops_.clear();verifications_.clear();
    {std::lock_guard lock(bridge_->mutex);bridge_->closed=true;bridge_->completion.reset();}
    (void)sender_.cancel(wake_);accounts_.clear();reconciliationRequired_.clear();submit_={};
}
}
