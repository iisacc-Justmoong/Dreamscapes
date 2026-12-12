#include "Dreamscapes/Views/Publishing/NativePublishingVerification.h"
#include "Dreamscapes/Views/Publishing/NativePublicationService.h"
#include "Dreamscapes/Native/NativeApplicationShell.h"
#ifdef DREAMSCAPES_VERIFICATION_WIDGET_TEST
#include "Dreamscapes/Views/Preferences/NativePreferencesWorkspaceView.h"
#include <iiGUI/WidgetState.h>
#endif
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
#ifdef DREAMSCAPES_VERIFICATION_WIDGET_TEST
template<class T> T take(ii::core::Result<T> result) {if (!result) throw std::runtime_error(result.error().message);return std::move(*result);}
#endif
struct Transport final : iiSocialIntegration::Transport {
    int calls=0;
    iiSocialIntegration::Request last;
    iiSocialIntegration::Response response{200,{},R"({"id":"42"})"};
    iiSocialIntegration::Response send(const iiSocialIntegration::Request &request,std::stop_token) override {
        ++calls;last=request;return response;
    }
};
}
int main() {
    try {
        using namespace dreamscapes::publishing;
        using iiSocialIntegration::Account;
        Transport transport;
        const auto now=std::chrono::system_clock::now();
        Account mastodon; mastodon.instanceUrl="https://example.social";mastodon.accessToken="fixture-secret";
        mastodon.scopes={"profile","write:statuses","write:media"};
        auto result=verifyPublishingAccount("mastodon",mastodon,transport,now);
        check(result.connection==ConnectionCheck::verified && result.publishing==PublishingCheck::scopesRecorded &&
              transport.last.method=="GET" && transport.last.url=="https://example.social/api/v1/accounts/verify_credentials" &&
              std::ranges::any_of(transport.last.headers,[](const auto &header){return header.first=="Authorization" && header.second=="Bearer fixture-secret";}) &&
              result.summary.find("fixture-secret")==std::string::npos,
              "Mastodon user verification did not use its scoped read-only endpoint");
        mastodon.scopes={"write:statuses","write:media"};
        result=verifyPublishingAccount("mastodon",mastodon,transport,now);
        check(result.connection==ConnectionCheck::tokenOnly && result.publishing==PublishingCheck::scopesRecorded &&
              transport.last.url.ends_with("/api/v1/apps/verify_credentials"),
              "legacy authorization incorrectly claimed to verify a user");
        mastodon.scopes={"profile","write:statuses"};
        result=verifyPublishingAccount("mastodon",mastodon,transport,now);
        check(result.connection==ConnectionCheck::verified && result.publishing==PublishingCheck::missingScopes,
              "missing publication scope appeared eligible");
        Account pin;pin.accessToken="fixture-secret";pin.targetId="42";pin.scopes={"boards:read","pins:write"};
        result=verifyPublishingAccount("pinterest",pin,transport,now);
        check(result.connection==ConnectionCheck::verified && result.publishing==PublishingCheck::scopesRecorded &&
              transport.last.method=="GET" && transport.last.url=="https://api.pinterest.com/v5/boards/42",
              "Pinterest board access was not verified");
        transport.response={200,{},R"({"id":"other"})"};
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::unavailable,
              "a mismatched board was accepted");
        transport.response={401,{},R"({"error":"fixture-secret"})"};
        result=verifyPublishingAccount("pinterest",pin,transport,now);
        check(result.connection==ConnectionCheck::denied && result.publishing==PublishingCheck::unknown &&
              result.summary.find("fixture-secret")==std::string::npos,"rejected authorization or secret handling was incorrect");
        transport.response={403,{},{}};
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::denied,"provider denial was not distinguished");
        transport.response={429,{},{}};
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::unavailable,"rate limiting was treated as an authorization failure");
        transport.response={};transport.response.transportFailed=true;
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::unavailable,
              "an unreachable provider appeared connected or denied");
        const auto before=transport.calls;
        mastodon.instanceUrl="https://example.social@evil.invalid";
        check(verifyPublishingAccount("mastodon",mastodon,transport,now).connection==ConnectionCheck::notConnected && transport.calls==before,
              "a credential was sent to an invalid origin");
        pin.targetId="42/path";
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::notConnected && transport.calls==before,
              "an invalid board was used as a request path");
        check(verifyPublishingAccount("youtube",pin,transport,now).publishing==PublishingCheck::manualOnly && transport.calls==before,
              "an unsupported provider was checked through an unapproved API");
        pin.targetId="42";pin.expiresAt=now-std::chrono::seconds(1);
        check(verifyPublishingAccount("pinterest",pin,transport,now).connection==ConnectionCheck::notConnected && transport.calls==before,
              "an expired grant reached the provider");

        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto shared=std::make_shared<Transport>();
        auto service=PublicationService::create(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},shared);
        mastodon.instanceUrl="https://example.social";mastodon.scopes={"profile","write:statuses","write:media"};
        good(service->configure("mastodon",mastodon));good(service->verify("mastodon"));
        check(service->verification("mastodon").connection==ConnectionCheck::checking && tasks.size()==1 && shared->calls==0,
              "verification did not report its asynchronous in-progress state");
        tasks.front()();tasks.clear();(void)loop.poll();
        check(service->verification("mastodon").connection==ConnectionCheck::verified,
              "the asynchronous verification result did not reach the owner");
        good(service->verify("mastodon"));auto stale=std::move(tasks.front());tasks.clear();
        auto replacement=mastodon;replacement.accessToken="different-token";good(service->configure("mastodon",replacement));
        stale();(void)loop.poll();
        check(service->verification("mastodon").connection==ConnectionCheck::notChecked,
              "an earlier account's verification overwrote a replacement");
        good(service->verify("mastodon"));stale=std::move(tasks.front());tasks.clear();good(service->forget("mastodon"));
        stale();(void)loop.poll();
        check(service->verification("mastodon").connection==ConnectionCheck::notChecked,
              "verification completed after the account was removed");
        service->close();

        auto shell=dreamscapes::native::NativeApplicationShell::create("<svg xmlns=\"http://www.w3.org/2000/svg\"/>");
        good(shell->connectPublication(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},
                                       {{"mastodon",mastodon}},shared));
        auto prefs=shell->preferencesWorkspace();good(prefs->select("Integration"));
        const auto rows=prefs->integrations.get();
        const auto row=std::ranges::find_if(rows,[](const auto &item){return item->id=="mastodon";});
        check(row!=rows.end() && (*row)->verifyVisible.get() && (*row)->verifyEnabled.get(),
              "the Integration view did not offer verification for a configured account");
        good((*row)->requestVerification());
        check(!(*row)->verifyEnabled.get() && (*row)->status.get().find("Checking")!=std::string::npos,
              "the Integration view did not show the in-progress check");
        tasks.front()();tasks.clear();(void)loop.poll();
        const auto targets=shell->publishingWorkspace()->targets.get();
        const auto target=std::ranges::find_if(targets,[](const auto &item){return item->id=="mastodon";});
        check((*row)->verifyEnabled.get() && (*row)->status.get().find("Account verified")!=std::string::npos &&
              target!=targets.end() && (*target)->accountStatus.get()==(*row)->status.get(),
              "preferences and publishing views did not show the same verification result");
        prefs->setIntegrationSetupHandlers([](std::string)->ii::core::Result<void>{return {};},
                                           [](std::string)->ii::core::Result<void>{return {};});
        good(prefs->showIntegrationSetup("mastodon"));
        check(prefs->integrationVerificationStatus.get().find("Account verified")!=std::string::npos,
              "the account setup view omitted the verification result");
        prefs->cancelIntegrationSetup();prefs->setIntegrationSetupHandlers({},{});
        good(prefs->select("General"));
        check(!(*row)->requestVerification(),"a hidden Integration row started a check");
        shell->disconnectPublication();

#ifdef DREAMSCAPES_VERIFICATION_WIDGET_TEST
        auto model=dreamscapes::preferences::WorkspaceModel::create({{"Integration","Integration"}});
        good(model->setIntegrationTargets({{"mastodon","Mastodon"}}));
        good(model->setIntegrationAccounts({"mastodon"}));
        std::string selected;
        model->setIntegrationVerifyHandler([&](std::string id)->ii::core::Result<void>{selected=std::move(id);return {};});
        ii::gui::detail::WidgetFrameHooks hooks;hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        auto root=take(state->content_host({},"verificationRoot",{1200,900}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return dreamscapes::preferences::buildWorkspace(builder,{},model);}));
        (void)take(state->drawing_snapshot({1200,900}));
        ii::gui::Widget checkButton;
        for (const auto &node:take(state->snapshots())) if (node.id=="integrationVerify" || node.id.ends_with("/integrationVerify")) {
            checkButton=take(state->find(node.id));break;
        }
        good(checkButton.activate());
        check(selected=="mastodon","the visible check button did not invoke its platform verification");
        state->close();
#endif
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
