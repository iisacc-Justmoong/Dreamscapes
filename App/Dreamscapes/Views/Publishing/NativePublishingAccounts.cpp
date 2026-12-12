#include "NativePublishingAccounts.h"
#include <iiAccountManager/NativeAccount.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <regex>
#include <stdexcept>
#include <utility>

namespace dreamscapes::publishing {
using namespace iisacc::accounts::native;
using namespace ii::network::wire;
using ii::core::ErrorCode;
namespace {
std::int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
}
std::optional<iiSocialIntegration::Account> decodePublishingGrant(const Object &value,std::string_view provider) {
    if (!automaticPublishingAllowed(provider)) return {};
    if (text(field(value,"status"))!="ready" || text(field(value,"provider"))!=provider) return {};
    auto kind=iiSocialIntegration::platform(provider);if (!kind) return {};
    iiSocialIntegration::Account result;result.accessToken=text(field(value,"accessToken"));
    if (result.accessToken.empty() || result.accessToken.size()>8192 ||
        !std::ranges::all_of(result.accessToken,[](unsigned char c){return c>=0x21 && c<=0x7e;})) return {};
    const auto scopes=array(field(value,"scopes"));if (scopes.empty() || scopes.size()>64) return {};
    for (const auto &item:scopes) {auto scope=text(item);if (scope.empty() || scope.size()>256) return {};result.scopes.push_back(std::move(scope));}
    const auto publisher=iiSocialIntegration::makePublisher(*kind);
    if (!publisher || !publisher->capability().officialPublishingApi) return {};
    const auto &required=publisher->capability().requiredScopes;
    for (const auto &scope:required) if (std::ranges::find(result.scopes,scope)==result.scopes.end()) return {};
    result.targetId=text(field(value,"targetId"));result.instanceUrl=text(field(value,"instanceUrl"));
    result.apiVersion=text(field(value,"apiVersion"));
    result.allowBillableRequests=boolean(field(value,"allowBillableRequests"));
    const auto &expiryValue=field(value,"expiresAt");
    if (expiryValue.kind()!=ii::core::ValueKind::null) {
        const auto expiry=number(expiryValue,-1);
        if (!std::isfinite(expiry) || expiry<=double(now()) || expiry>double(now()+367*86400)) return {};
        result.expiresAt=std::chrono::system_clock::time_point{std::chrono::seconds{static_cast<std::int64_t>(expiry)}};
    }
    // Accept the user's HTTPS instance, while excluding paths, user-info,
    // fragments and control characters that could redirect credentials.
    if (provider=="mastodon") {
        static const std::regex origin(R"(^https://[A-Za-z0-9][A-Za-z0-9.-]*(?::[0-9]{1,5})?$)");
        if (result.instanceUrl.size()>512 || !std::regex_match(result.instanceUrl,origin)) return {};
    }
    if ((provider=="facebook" || provider=="instagram" || provider=="threads" || provider=="pinterest") &&
        (result.targetId.empty() || !std::ranges::all_of(result.targetId,[](char c){return c>='0' && c<='9';}))) return {};
    if (provider=="tumblr" && !result.targetId.starts_with("t:")) return {};
    if (provider=="x" && !result.allowBillableRequests) return {};
    if (provider=="linkedin" && !result.targetId.starts_with("urn:li:person:")) return {};
    if (provider=="youtube" && !result.targetId.empty()) return {};
    return result;
}
std::string localPublishingStoreKey(std::string_view provider) {
    return "publishing-grant-"+std::string(provider);
}
std::optional<std::string> canonicalLocalPublishingGrant(std::string_view provider,std::string_view input) {
    if (input.empty() || input.size()>65536 || !automaticPublishingAllowed(provider)) return {};
    const auto decoded=parse_json(input,65536);
    if (!decoded) return {};
    const auto source=decoded->get<Object>();
    if (!source) return {};
    const auto &value=source->get();
    if (text(field(value,"credentialOwner"))!="user" || text(field(value,"provider"))!=provider) return {};
    Object result{{"status",Value("ready")},{"provider",Value(std::string(provider))},{"credentialOwner",Value("user")}};
    // Unrelated input fields are never persisted. Pinterest needs the user's
    // own client secret and refresh token to renew a short-lived grant; these
    // are retained only in the same device-local protected store as the token.
    constexpr std::array keys{"accessToken","scopes","targetId","instanceUrl","apiVersion","expiresAt","allowBillableRequests"};
    for (const auto key:keys) if (auto it=value.find(key);it!=value.end()) result.emplace(key,it->second);
    if (provider=="pinterest") for (const auto key:{"clientId","clientSecret","refreshToken"})
        if (auto it=value.find(key);it!=value.end()) result.emplace(key,it->second);
    if (!decodePublishingGrant(result,provider)) return {};
    auto json=ii::network::wire::json(Value(std::move(result)),65536);
    if (json.empty()) return {};
    return json;
}
PublishingAccounts::PublishingAccounts(ii::runtime::EventLoop &loop,Submit submit,
    std::shared_ptr<preferences::WorkspaceModel> preferences,std::shared_ptr<PublicationService> publication,ReadGrant read,
    WriteGrant write,OpenUrl open,std::shared_ptr<iiSocialIntegration::Transport> transport,CopyText copy)
    :sender_(loop.sender()),loop_(&loop),submit_(std::move(submit)),read_(std::move(read)),write_(std::move(write)),open_(std::move(open)),copy_(std::move(copy)),
     transport_(std::move(transport)),preferences_(std::move(preferences)),publication_(std::move(publication)) {
    if (!submit_ || !read_ || preferences_.expired() || publication_.expired())
        throw std::invalid_argument("Local publishing accounts require a worker and publication model");
}
std::shared_ptr<PublishingAccounts> PublishingAccounts::create(ii::runtime::EventLoop &loop,Submit submit,
    std::shared_ptr<preferences::WorkspaceModel> preferences,std::shared_ptr<PublicationService> publication,ReadGrant read,
    WriteGrant write,OpenUrl open,std::shared_ptr<iiSocialIntegration::Transport> transport,CopyText copy) {
    auto result=std::shared_ptr<PublishingAccounts>(new PublishingAccounts(loop,std::move(submit),
        std::move(preferences),std::move(publication),std::move(read),std::move(write),std::move(open),std::move(transport),std::move(copy)));
    result->start();return result;
}
void PublishingAccounts::start() {
    const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    if (auto model=preferences_.lock()) model->setIntegrationLoginHandler([weak](std::string id)->ii::core::Result<void> {
        if (auto self=weak.lock()) {
            if ((id=="mastodon" || id=="pinterest") && self->write_ && self->open_) {
                if (auto prefs=self->preferences_.lock()) return prefs->showIntegrationSetup(std::move(id));
            }
            return self->load(std::move(id),true);
        }
        return ii::core::fail(ErrorCode::closed,"Publishing account service is closed");
    });
    if (write_ && open_) if (auto model=preferences_.lock()) {
        if (!transport_) transport_=std::make_shared<iiSocialIntegration::CurlTransport>();
        model->setIntegrationSetupHandlers(
            [weak](std::string instance)->ii::core::Result<void> {if (auto self=weak.lock()) return self->beginMastodon(std::move(instance),true);return ii::core::fail(ErrorCode::closed,"Account service is closed");},
            [weak](std::string code)->ii::core::Result<void> {if (auto self=weak.lock()) return self->finishMastodon(std::move(code));return ii::core::fail(ErrorCode::closed,"Account service is closed");},
            [weak] {if (auto self=weak.lock()) self->cancelMastodon();});
        model->setMastodonManualHandler([weak](std::string instance)->ii::core::Result<void> {
            if (auto self=weak.lock()) return self->beginMastodon(std::move(instance),false);
            return ii::core::fail(ErrorCode::closed,"Account service is closed");
        });
        model->setPinterestSetupHandlers(
            [weak](std::string id,std::string secret,std::string redirect)->ii::core::Result<void> {
                if (auto self=weak.lock()) return self->beginPinterest(std::move(id),std::move(secret),std::move(redirect));
                return ii::core::fail(ErrorCode::closed,"Account service is closed");},
            [weak](std::string callback)->ii::core::Result<void> {
                if (auto self=weak.lock()) return self->finishPinterest(std::move(callback));
                return ii::core::fail(ErrorCode::closed,"Account service is closed");},
            [weak](int board)->ii::core::Result<void> {
                if (auto self=weak.lock()) return self->choosePinterestBoard(board);
                return ii::core::fail(ErrorCode::closed,"Account service is closed");});
        model->setIntegrationReloadHandler([weak](std::string provider)->ii::core::Result<void> {
            if (auto self=weak.lock()) return self->load(std::move(provider),true);
            return ii::core::fail(ErrorCode::closed,"Account service is closed");
        });
        model->setPinterestCallbackHandlers(
            [weak]()->ii::core::Result<std::string> {
                if (auto self=weak.lock()) return self->preparePinterestCallback();
                return ii::core::fail(ErrorCode::closed,"Account service is closed");},
            [weak](std::string_view value)->ii::core::Result<void> {
                if (auto self=weak.lock();self && self->active_ && self->copy_) return self->copy_(value);
                return ii::core::fail(ErrorCode::unsupported,"Clipboard is unavailable");});
    }
    for (const auto &cap:iiSocialIntegration::capabilities())
        if (automaticPublishingAllowed(cap.id)) (void)load(cap.id,false);
}
ii::core::Result<void> PublishingAccounts::beginMastodon(std::string instance,bool automatic) {
    if (!active_ || !transport_ || !write_ || !open_) return ii::core::fail(ErrorCode::unsupported,"Secure local account setup is unavailable");
    cancelMastodon();const auto generation=++authorizationGeneration_;const auto sender=sender_;const auto transport=transport_;
    std::string redirect;
    const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    if (automatic) {
        auto receiver=OAuthCallback::create(*loop_,"/oauth/mastodon",[weak](std::string callback) {
            auto self=weak.lock();if (!self || !self->active_ || !self->mastodon_) return false;
            auto code=matchingOAuthCode(self->mastodon_->redirect,self->mastodon_->state,callback);if (!code) return false;
            const auto current=self->authorizationGeneration_;const auto sender=self->sender_;
            return bool(sender.post([weak,current,code=std::move(*code)]() mutable {
                auto owner=weak.lock();if (!owner || !owner->active_ || owner->authorizationGeneration_!=current) return;
                auto result=owner->finishMastodon(std::move(code));
                if (!result) if (auto model=owner->preferences_.lock()) model->setIntegrationSetupStatus(result.error().message,false);
            }));
        });
        auto prepared=receiver->start();if (!prepared) return std::unexpected(prepared.error());
        redirect=std::move(*prepared);mastodonCallback_=std::move(receiver);
    }
    if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Registering with your server…",true);
    bool accepted=false;
    try {accepted=submit_([weak,sender,transport,generation,instance=std::move(instance),redirect=std::move(redirect)] {
        auto result=beginMastodonAuthorization(instance,*transport,{},redirect);
        (void)sender.post([weak,generation,result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self || !self->active_ || self->authorizationGeneration_!=generation) return;
            auto model=self->preferences_.lock();if (!model || model->integrationSetup.get()!="mastodon") return;
            if (!result) {if (self->mastodonCallback_) self->mastodonCallback_->close();self->mastodonCallback_.reset();
                model->setIntegrationSetupStatus(result.error().message+" · You can try manual authorization",false);return;}
            self->mastodon_=std::move(*result);
            auto opened=self->open_(self->mastodon_->authorizationUrl);
            if (!opened) {self->mastodon_.reset();if (self->mastodonCallback_) self->mastodonCallback_->close();self->mastodonCallback_.reset();
                model->setIntegrationSetupStatus("Cannot open the authorization page",false);return;}
            model->setIntegrationSetupStatus(self->mastodonCallback_?
                "Approve access in your browser; Dreamscapes will receive the callback on this device.":
                "Approve access in your browser, then paste the code shown there.",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {if (mastodonCallback_) mastodonCallback_->close();mastodonCallback_.reset();
        if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Account worker is unavailable",false);
        return ii::core::fail(ErrorCode::failed,"Account worker is unavailable");}
    return {};
}
ii::core::Result<void> PublishingAccounts::finishMastodon(std::string code) {
    if (!active_ || !mastodon_ || code.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Open authorization and enter the code first");
    auto pending=std::move(*mastodon_);mastodon_.reset();const auto generation=++authorizationGeneration_;
    const auto sender=sender_;const auto transport=transport_;const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Completing authorization…",true);
    bool accepted=false;
    try {accepted=submit_([weak,sender,transport,generation,pending=std::move(pending),code=std::move(code)] {
        auto result=finishMastodonAuthorization(pending,code,*transport);
        (void)sender.post([weak,generation,result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self || !self->active_ || self->authorizationGeneration_!=generation) return;
            auto model=self->preferences_.lock();if (!model || model->integrationSetup.get()!="mastodon") return;
            if (!result) {model->setIntegrationSetupStatus(result.error().message,false);return;}
            auto canonical=canonicalLocalPublishingGrant("mastodon",*result);
            auto json=canonical?parse_json(*canonical,65536):std::nullopt;
            auto account=json?decodePublishingGrant(object(*json),"mastodon"):std::nullopt;
            if (!canonical || !account || !self->write_("mastodon",*canonical)) {
                model->setIntegrationSetupStatus("Could not save the authorization in protected local storage",false);return;
            }
            ++self->generations_["mastodon"];
            auto publication=self->publication_.lock();
            if (!publication || !publication->configure("mastodon",std::move(*account))) {
                model->setIntegrationSetupStatus("The account was saved but could not be loaded",false);return;
            }
            self->managed_.insert("mastodon");model->setIntegrationSetupStatus("Account connected on this device",false);
            (void)publication->verify("mastodon");
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Account worker is unavailable; start again",false);
        return ii::core::fail(ErrorCode::failed,"Account worker is unavailable");}
    return {};
}
ii::core::Result<void> PublishingAccounts::beginPinterest(std::string id,std::string secret,std::string redirect) {
    if (!active_ || !write_ || !open_) return ii::core::fail(ErrorCode::unsupported,"Secure local account setup is unavailable");
    ++authorizationGeneration_;mastodon_.reset();pinterest_.reset();pinterestResult_.reset();
    if (mastodonCallback_) mastodonCallback_->close();mastodonCallback_.reset();
    if (pinterestCallback_ && pinterestCallback_->redirect()!=redirect) {pinterestCallback_->close();pinterestCallback_.reset();}
    auto pending=beginPinterestAuthorization(std::move(id),std::move(secret),std::move(redirect));
    if (!pending) return std::unexpected(pending.error());
    pinterest_=std::move(*pending);auto opened=open_(pinterest_->authorizationUrl);
    if (!opened) {pinterest_.reset();return ii::core::fail(ErrorCode::failed,"Cannot open the Pinterest authorization page");}
    if (auto model=preferences_.lock()) model->setIntegrationSetupStatus(pinterestCallback_?
        "Approve access in your browser; Dreamscapes will receive the callback on this device.":
        "Approve access, then paste the complete callback URL from your registered endpoint.",false);
    return {};
}
ii::core::Result<void> PublishingAccounts::finishPinterest(std::string callback) {
    if (!active_ || !pinterest_ || callback.empty()) return ii::core::fail(ErrorCode::invalid_argument,"Open authorization and paste the callback URL first");
    if (!matchesPinterestCallback(*pinterest_,callback)) return ii::core::fail(ErrorCode::invalid_argument,"The callback URL or authorization state does not match");
    auto pending=std::move(*pinterest_);pinterest_.reset();const auto generation=++authorizationGeneration_;
    const auto sender=sender_;const auto transport=transport_;const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Authorizing and loading your boards…",true);
    bool accepted=false;
    try {accepted=submit_([weak,sender,transport,generation,pending=std::move(pending),callback=std::move(callback)] {
        auto result=finishPinterestAuthorization(pending,callback,*transport);
        (void)sender.post([weak,generation,result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self || !self->active_ || self->authorizationGeneration_!=generation) return;
            auto model=self->preferences_.lock();if (!model || model->integrationSetup.get()!="pinterest") return;
            if (!result) {model->setIntegrationSetupStatus(result.error().message,false);return;}
            self->pinterestResult_=std::move(*result);std::vector<std::string> names;
            for (const auto &board:self->pinterestResult_->boards) names.push_back(board.name+" ("+board.id+")");
            model->setIntegrationBoards(std::move(names));model->setIntegrationSetupStatus("Select a board and connect this device.",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Account worker is unavailable; start again",false);
        return ii::core::fail(ErrorCode::failed,"Account worker is unavailable");}
    return {};
}
ii::core::Result<std::string> PublishingAccounts::preparePinterestCallback() {
    if (!active_ || !write_ || !open_ || !loop_) return ii::core::fail(ErrorCode::unsupported,"Device callback is unavailable");
    cancelMastodon();const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    auto receiver=OAuthCallback::create(*loop_,"/oauth/pinterest",[weak](std::string callback) {
        auto self=weak.lock();if (!self || !self->active_ || !self->pinterest_ ||
            !matchesPinterestCallback(*self->pinterest_,callback)) return false;
        const auto generation=self->authorizationGeneration_;const auto sender=self->sender_;
        return bool(sender.post([weak,generation,callback=std::move(callback)]() mutable {
            auto owner=weak.lock();if (!owner || !owner->active_ || owner->authorizationGeneration_!=generation) return;
            auto result=owner->finishPinterest(std::move(callback));
            if (!result) if (auto model=owner->preferences_.lock()) model->setIntegrationSetupStatus(result.error().message,false);
        }));
    });
    auto result=receiver->start();if (!result) return std::unexpected(result.error());
    pinterestCallback_=std::move(receiver);return result;
}
ii::core::Result<void> PublishingAccounts::choosePinterestBoard(int index) {
    if (!active_ || !pinterestResult_ || index<0 || static_cast<std::size_t>(index)>=pinterestResult_->boards.size())
        return ii::core::fail(ErrorCode::invalid_argument,"Select a Pinterest board");
    auto parsed=parse_json(pinterestResult_->grant,65536);if (!parsed) return ii::core::fail(ErrorCode::failed,"Invalid Pinterest authorization");
    auto grant=object(*parsed);grant["targetId"]=Value(pinterestResult_->boards[static_cast<std::size_t>(index)].id);
    auto canonical=canonicalLocalPublishingGrant("pinterest",json(Value(std::move(grant)),65536));
    auto saved=canonical?parse_json(*canonical,65536):std::nullopt;
    auto account=saved?decodePublishingGrant(object(*saved),"pinterest"):std::nullopt;
    if (!canonical || !account || !write_("pinterest",*canonical))
        return ii::core::fail(ErrorCode::failed,"Could not save Pinterest authorization in protected local storage");
    ++generations_["pinterest"];auto publication=publication_.lock();
    if (!publication || !publication->configure("pinterest",std::move(*account)))
        return ii::core::fail(ErrorCode::failed,"The account was saved but could not be loaded");
    pinterestResult_.reset();managed_.insert("pinterest");
    if (auto model=preferences_.lock()) model->setIntegrationSetupStatus("Board connected on this device; Pinterest access tier still applies.",false);
    (void)publication->verify("pinterest");
    return {};
}
void PublishingAccounts::cancelMastodon() {
    ++authorizationGeneration_;mastodon_.reset();pinterest_.reset();pinterestResult_.reset();
    if (mastodonCallback_) mastodonCallback_->close();mastodonCallback_.reset();
    if (pinterestCallback_) pinterestCallback_->close();pinterestCallback_.reset();
}
ii::core::Result<void> PublishingAccounts::load(std::string provider,bool requested) {
    if (!active_) return ii::core::fail(ErrorCode::closed,"Publishing account service is closed");
    if (!automaticPublishingAllowed(provider)) return ii::core::fail(ErrorCode::unsupported,
        "Use the platform website to complete this publication");
    const auto kind=iiSocialIntegration::platform(provider);
    if (!kind || !iiSocialIntegration::makePublisher(*kind)->capability().officialPublishingApi)
        return ii::core::fail(ErrorCode::invalid_argument,"Unknown social platform");
    const auto generation=++generations_[provider];const auto sender=sender_;const auto read=read_;const auto transport=transport_;
    const std::weak_ptr<PublishingAccounts> weak=shared_from_this();
    if (!submit_([weak,sender,read,transport,provider,generation,requested] {
        std::optional<iiSocialIntegration::Account> account;
        std::optional<std::string> refreshed;
        bool supported=false;
        try {
            auto saved=read(provider);
            supported=saved.status!=SecretResult::Status::error;
            if (saved.status==SecretResult::Status::found) {
                if (provider=="pinterest" && transport) {
                    auto value=parse_json(saved.bytes,65536);
                    if (value) {
                        const auto &item=object(*value);const auto expiry=number(field(item,"expiresAt"),0);
                        if (expiry>0 && expiry<=double(now()+300) && !text(field(item,"refreshToken")).empty()) {
                            auto renewal=refreshPinterestAuthorization(saved.bytes,*transport);
                            if (renewal) {saved.bytes=std::move(*renewal);refreshed=saved.bytes;}
                            else saved.bytes.clear();
                        }
                    }
                }
                if (auto canonical=canonicalLocalPublishingGrant(provider,saved.bytes)) {
                    auto value=parse_json(*canonical,65536);
                    if (value) account=decodePublishingGrant(object(*value),provider);
                }
            }
        } catch (...) {supported=false;}
        (void)sender.post([weak,provider,generation,requested,supported,account=std::move(account),refreshed=std::move(refreshed)]() mutable {
            auto self=weak.lock();if (!self || !self->active_ || self->generations_[provider]!=generation) return;
            bool configured=false;
            if (refreshed && (!self->write_ || !self->write_(provider,*refreshed))) account.reset();
            if (account) if (auto publication=self->publication_.lock()) {
                configured=bool(publication->configure(provider,std::move(*account)));
                if (configured) self->managed_.insert(provider);
            }
            if (!configured && self->managed_.erase(provider))
                if (auto publication=self->publication_.lock()) (void)publication->forget(provider);
            if (requested) if (auto model=self->preferences_.lock()) {
                const auto message=configured?"Local publishing grant loaded; provider access is not yet verified":
                    supported?"No usable local grant. Import your own developer-app authorization with --publishing-import":
                    "OS-protected credential storage is unavailable";
                (void)model->setCategoryStatus("Integration",message);
                if (model->integrationSetup.get()==provider) model->setIntegrationSetupStatus(message,false);
            }
            if (requested && configured) if (auto publication=self->publication_.lock()) (void)publication->verify(provider);
        });
    })) return ii::core::fail(ErrorCode::failed,"Account worker is unavailable");
    return {};
}
void PublishingAccounts::close() {
    if (!active_) return;active_=false;
    cancelMastodon();
    if (auto model=preferences_.lock()) {model->setPinterestCallbackHandlers({},{});model->setMastodonManualHandler({});model->setIntegrationReloadHandler({});model->setPinterestSetupHandlers({}, {}, {});model->setIntegrationSetupHandlers({},{});model->setIntegrationLoginHandler({});}
    submit_={};read_={};write_={};open_={};copy_={};transport_.reset();loop_=nullptr;
}
PublishingAccounts::~PublishingAccounts() {close();}
}
