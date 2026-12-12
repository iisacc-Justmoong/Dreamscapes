#include "Dreamscapes/Views/Publishing/NativeMastodonAuthorization.h"
#include "Dreamscapes/Views/Publishing/NativePinterestAuthorization.h"
#include "Dreamscapes/Views/Publishing/NativePublishingAccounts.h"
#include "Dreamscapes/Views/Publishing/NativePublishWorkspace.h"
#include "Dreamscapes/Views/Publishing/NativeManualPublishing.h"
#include <iiFileProvider>
#include <iiNetwork/Wire.h>
#include <iiNetwork/Http.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> result) {if (!result) throw std::runtime_error(result.error().message);}
template<class T> T take(ii::core::Result<T> result) {if (!result) throw std::runtime_error(result.error().message);return std::move(*result);}
struct FakeTransport final : iiSocialIntegration::Transport {
    int calls=0;bool oldServer=false,missingScope=false,ambiguousPost=false;
    iiSocialIntegration::Response send(const iiSocialIntegration::Request &request,std::stop_token) override {
        ++calls;
        if (request.url=="https://example.social/api/v2/instance")
            return {200,{},oldServer?R"({"version":"4.2.9"})":R"({"version":"4.3.2","configuration":{"statuses":{"max_media_attachments":4,"max_characters":500}}})"};
        if (request.url=="https://example.social/api/v1/apps") {
            check(request.body.find("write%3Astatuses")!=std::string::npos && request.body.find("profile")!=std::string::npos,
                  "Mastodon registration omitted publishing or account verification scopes");
            return {200,{},R"({"client_id":"fixture-client","client_secret":"fixture-secret"})"};
        }
        if (request.url=="https://example.social/oauth/token") {
            check(request.body.find("code_verifier=")!=std::string::npos,"Mastodon token exchange omitted PKCE");
            return {200,{},missingScope?R"({"access_token":"fixture-access","token_type":"Bearer","scope":"write:statuses"})":
                R"({"access_token":"fixture-access","token_type":"Bearer","scope":"profile write:statuses write:media"})"};
        }
        if (request.url=="https://example.social/api/v1/accounts/verify_credentials" ||
            request.url=="https://example.social/api/v1/apps/verify_credentials") return {200,{},R"({"id":"42"})"};
        if (request.url=="https://api.pinterest.com/v5/oauth/token") {
            check(request.headers.size()==2 && request.headers[1].second.starts_with("Basic "),"Pinterest client authentication was missing");
            return {200,{},R"({"access_token":"pin-access","refresh_token":"pin-refresh","token_type":"bearer","expires_in":3600,"scope":"boards:read pins:write"})"};
        }
        if (request.url=="https://api.pinterest.com/v5/boards?page_size=250")
            return {200,{},R"({"items":[{"id":"1234","name":"Artwork"}],"bookmark":null})"};
        if (request.url=="https://api.pinterest.com/v5/boards/1234") return {200,{},R"({"id":"1234"})"};
        if (request.url=="https://example.social/api/v1/statuses") {
            if (ambiguousPost) {iiSocialIntegration::Response response;response.transportFailed=true;response.mayHaveBeenSent=true;return response;}
            return {200,{},R"({"id":"42","url":"https://example.social/@user/42"})"};
        }
        throw std::runtime_error("Unexpected network request");
    }
};
}
int main() {
    try {
        using namespace dreamscapes::publishing;
        using namespace ii::network::wire;
        auto transport=std::make_shared<FakeTransport>();
        check(!beginMastodonAuthorization("https://example.social@evil.test",*transport) && transport->calls==0,
              "Mastodon accepted a credential-leaking origin");
        transport->oldServer=true;
        check(!beginMastodonAuthorization("https://example.social",*transport) && transport->calls==1,
              "a server without PKCE support was accepted");
        transport->oldServer=false;
        auto mastodon=take(beginMastodonAuthorization("https://example.social/",*transport));
        check(mastodon.authorizationUrl.find("fixture-secret")==std::string::npos &&
              mastodon.authorizationUrl.find("code_challenge_method=S256")!=std::string::npos,
              "Mastodon authorization exposed its secret or omitted PKCE");
        transport->missingScope=true;
        check(!finishMastodonAuthorization(mastodon,"code",*transport),"an incomplete Mastodon grant was accepted");
        transport->missingScope=false;
        auto mastodonGrant=take(finishMastodonAuthorization(mastodon,"code",*transport));
        check(canonicalLocalPublishingGrant("mastodon",mastodonGrant).has_value(),"Mastodon grant did not round-trip");
        auto pin=take(beginPinterestAuthorization("client","secret","https://owner.example/callback"));
        check(pin.authorizationUrl.find("secret")==std::string::npos,"Pinterest secret appeared in the authorization URL");
        const auto before=transport->calls;
        check(!finishPinterestAuthorization(pin,"https://owner.example/callback?code=abc&state=wrong",*transport) && transport->calls==before,
              "Pinterest callback with an invalid state reached the token endpoint");
        check(!matchesPinterestCallback(pin,"https://owner.example/callback?code=abc&code=def&state="+pin.state),
              "a callback with duplicate authorization codes was accepted");
        auto pinResult=take(finishPinterestAuthorization(pin,"https://owner.example/callback?code=abc&state="+pin.state,*transport));
        check(pinResult.boards.size()==1 && pinResult.boards.front().id=="1234","Pinterest boards were not loaded");
        auto pinParsed=parse_json(pinResult.grant,65536);check(bool(pinParsed),"Pinterest grant is invalid JSON");
        auto pinGrant=object(*pinParsed);pinGrant["targetId"]=Value("1234");
        auto canonical=canonicalLocalPublishingGrant("pinterest",json(Value(std::move(pinGrant)),65536));
        check(canonical && canonical->find("pin-refresh")!=std::string::npos && canonical->find("secret")!=std::string::npos,
              "Pinterest refresh credentials did not survive the local grant");
        auto renewed=take(refreshPinterestAuthorization(*canonical,*transport));
        check(canonicalLocalPublishingGrant("pinterest",renewed).has_value(),"Pinterest refresh did not preserve its board and scopes");
        iiSocialIntegration::ReviewSource intentSource;intentSource.post.text="A & 한";
        auto intentPlan=iiSocialIntegration::planPublication(iiSocialIntegration::Platform::X,intentSource);
        auto intent=manualPublishingIntent("x",intentPlan);
        check(intent.includesText && intent.url=="https://x.com/intent/tweet?text=A%20%26%20%ED%95%9C",
              "X intent did not preserve UTF-8 text safely");
        auto threadsPlan=iiSocialIntegration::planPublication(iiSocialIntegration::Platform::Threads,intentSource);
        check(manualPublishingIntent("threads",threadsPlan).url.starts_with("https://www.threads.com/intent/post?text="),
              "Threads intent did not open its documented composer");
        intentPlan.posts.push_back(intentPlan.posts.front());
        check(!manualPublishingIntent("x",intentPlan).includesText && !manualPublishingCaption(intentPlan),
              "a multi-part draft was silently truncated or merged");

        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto submit=[&](ii::runtime::Task task) {tasks.push_back(std::move(task));return true;};
        auto run=[&] {auto batch=std::move(tasks);tasks.clear();for (auto &task:batch) task();(void)loop.poll();};
        auto requestLocal=[&](std::string url,std::string host=std::string{}) {
            ii::network::Http client(loop);ii::network::HttpRequest request;request.url=std::move(url);request.proxy.type=ii::network::ProxyType::disabled;
            if (!host.empty()) request.headers["Host"]=std::move(host);
            bool done=false;long status=0;std::string body;
            check(client.start(std::move(request),[&](auto value) {status=value.status;body=std::move(value.body);done=true;}),"callback request was not admitted");
            const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
            while (!done && std::chrono::steady_clock::now()<until) {(void)loop.poll();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            check(done && body.find("secret")==std::string::npos && body.find("code=")==std::string::npos,"callback response leaked credentials or timed out");return status;
        };
        auto parameter=[](const std::string &url,std::string_view key) {
            const auto prefix=std::string(key)+"=";auto at=url.find(prefix);
            if (at==std::string::npos) throw std::runtime_error("authorization parameter is missing");
            at+=prefix.size();const auto end=url.find('&',at);auto decoded=percent_decode(std::string_view(url).substr(at,end-at));
            if (!decoded) throw std::runtime_error("invalid authorization parameter");return *decoded;
        };
        auto publication=PublicationService::create(loop,submit,transport);
        for (const auto *id:{"x","linkedin","youtube","facebook","instagram","threads","tumblr"}) {
            iiSocialIntegration::Account account;account.accessToken="fixture";
            check(!publication->configure(id,std::move(account)),"a manual target accepted an automatic account");
        }
        auto prefs=dreamscapes::preferences::WorkspaceModel::create({{"Integration","Integration"}});
        good(prefs->setIntegrationTargets({{"mastodon","Mastodon"},{"pinterest","Pinterest"},{"x","X"}}));
        good(prefs->select("Integration"));std::string opened,stored,copied;
        auto manager=PublishingAccounts::create(loop,submit,prefs,publication,
            [](std::string_view) {return iisacc::accounts::native::SecretResult{iisacc::accounts::native::SecretResult::Status::not_found,{}};},
            [&](std::string_view,std::string_view bytes) {stored=bytes;return true;},
            [&](std::string_view url)->ii::core::Result<void> {opened=url;return {};},transport,
            [&](std::string_view value)->ii::core::Result<void> {copied=value;return {};});
        run();good(prefs->integrations.get()[0]->requestLogin());
        (void)prefs->integrationServer.set("https://example.social");good(prefs->beginIntegrationSetup());run();
        check(opened.starts_with("https://example.social/oauth/authorize?") && !prefs->integrationBusy.get(),"Mastodon browser step did not complete");
        const auto mastodonCallback=parameter(opened,"redirect_uri"),mastodonState=parameter(opened,"state");
        check(mastodonCallback.starts_with("http://127.0.0.1:") && !prefs->integrationMastodonManual.get(),"Mastodon did not register its device callback");
        check(requestLocal(mastodonCallback+"?code=code&state=wrong")==400 && tasks.empty(),"invalid Mastodon state reached token exchange");
        check(requestLocal(mastodonCallback+"?code=code&state="+mastodonState)==200,"Mastodon callback was not accepted");
        check(requestLocal(mastodonCallback+"?code=code&state="+mastodonState)==400,"Mastodon callback was accepted twice");run();
        check(publication->hasAccount("mastodon") && stored.find("fixture-access")!=std::string::npos &&
              prefs->integrationSetupStatus.get().find("fixture")==std::string::npos,"Mastodon account was not securely projected");
        run();check(publication->verification("mastodon").connection==ConnectionCheck::verified,
                    "a newly connected Mastodon account was not checked");
        prefs->cancelIntegrationSetup();good(prefs->integrations.get()[0]->requestLogin());
        (void)prefs->integrationServer.set("https://example.social");good(prefs->beginManualMastodonSetup());run();
        check(prefs->integrationMastodonManual.get() && parameter(opened,"redirect_uri")=="urn:ietf:wg:oauth:2.0:oob",
              "Mastodon manual authorization fallback was unavailable");
        (void)prefs->integrationCode.set("code");good(prefs->finishIntegrationSetup());
        check(prefs->integrationCode.get().empty(),"Mastodon code was retained in the view model");run();
        run();
        prefs->cancelIntegrationSetup();good(prefs->integrations.get()[1]->requestLogin());
        (void)prefs->integrationClientId.set("client");(void)prefs->integrationClientSecret.set("secret");
        (void)prefs->integrationRedirect.set("https://owner.example/callback");good(prefs->beginIntegrationSetup());
        check(prefs->integrationClientSecret.get().empty(),"Pinterest client secret was retained in the view model");
        const auto stateAt=opened.find("&state=");check(stateAt!=std::string::npos,"Pinterest state is missing");
        (void)prefs->integrationCode.set("https://owner.example/callback?code=abc&state="+opened.substr(stateAt+7));
        good(prefs->finishIntegrationSetup());run();
        check(prefs->integrationHasBoards.get() && prefs->integrationBoards.get().size()==1,"Pinterest board selection was not presented");
        good(prefs->finishIntegrationSetup());
        check(publication->hasAccount("pinterest") && stored.find("pin-refresh")!=std::string::npos,
              "Pinterest authorization was not stored and connected");
        run();check(publication->verification("pinterest").connection==ConnectionCheck::verified,
                    "a newly selected Pinterest board was not checked");
        check(!prefs->integrations.get()[2]->requestLogin(),"manual X row invoked automatic account setup");
        prefs->cancelIntegrationSetup();good(prefs->integrations.get()[1]->requestLogin());
        good(prefs->prepareIntegrationCallback());const auto callback=prefs->integrationRedirect.get();
        check(callback.starts_with("http://127.0.0.1:") && prefs->integrationDeviceCallback.get(),"device callback was not prepared");
        good(prefs->copyIntegrationCallback());check(copied==callback,"the exact registered callback was not copied");
        (void)prefs->integrationClientId.set("client");(void)prefs->integrationClientSecret.set("secret");good(prefs->beginIntegrationSetup());
        const auto localState=opened.find("&state=");check(localState!=std::string::npos,"local callback state is missing");
        const auto state=opened.substr(localState+7);
        check(requestLocal(callback+"?code=fixture&state=wrong")==400 && tasks.empty(),"invalid local state reached token exchange");
        check(requestLocal(callback+"?code=fixture&state="+state,"untrusted.example")==400 && tasks.empty(),
              "the local receiver accepted an untrusted Host header");
        check(requestLocal(callback+"?code=fixture&state="+state)==200,"valid local callback was not accepted");
        check(requestLocal(callback+"?code=fixture&state="+state)==400,"local authorization callback was accepted twice");
        run();check(prefs->integrationHasBoards.get(),"the callback did not automatically load the Pinterest boards");
        good(prefs->finishIntegrationSetup());
        run();
        prefs->cancelIntegrationSetup();good(prefs->integrations.get()[1]->requestLogin());good(prefs->prepareIntegrationCallback());
        prefs->editIntegrationRedirect("https://owner.example/callback");
        check(!prefs->integrationDeviceCallback.get(),"editing the redirect did not retire the device callback");
        prefs->cancelIntegrationSetup();
        iiSocialIntegration::ReviewSource sourceText;sourceText.post.text="Hello";
        auto plan=iiSocialIntegration::planPublication(iiSocialIntegration::Platform::Mastodon,sourceText);
        transport->ambiguousPost=true;good(publication->submit({{"mastodon",plan}},{}));run();
        check(publication->requiresReconciliation("mastodon") && !publication->submit({{"mastodon",plan}},{}),
              "an ambiguous result could be retried without checking the provider");
        good(publication->acknowledgeReconciliation("mastodon"));
        check(!publication->requiresReconciliation("mastodon"),"an explicit provider check did not clear the retry block");

        auto document=dreamscapes::native::DocumentSession::create();
        iiSharedCanvas::Document canvas;canvas.extent={8,8};
        canvas.publicationMetadata=iiSharedCanvas::PublicationMetadata{.description="A & 한"};
        good(document->attach(canvas,"intent.iisc"));
        auto workspace=WorkspaceModel::create(document);std::string openedDraft,copiedDraft;
        workspace->setOpenPlatformHandler([&](std::string_view url)->ii::core::Result<void> {openedDraft=url;return {};});
        workspace->setCopyCaptionHandler([&](std::string_view text)->ii::core::Result<void> {copiedDraft=text;return {};});
        good(workspace->setReviewSource(intentSource));good(workspace->select("x"));
        check(workspace->openPlatformText.get()=="Open with draft","the UI did not disclose draft handoff");
        good(workspace->openManualPlatform());
        check(openedDraft.starts_with("https://x.com/intent/tweet?text=") && workspace->manualStatus.get().find("Add media")!=std::string::npos,
              "the selected draft was not handed to the composer");
        good(workspace->copyManualCaption());check(copiedDraft=="A & 한","caption copy did not preserve reviewed content");
        auto manual=ManualPublishing::create(loop,submit,document);ii::gui::FileDialogCompletion complete;
        manual->setPicker([&](auto options,auto callback)->ii::core::Result<void> {
            check(options.mode==ii::gui::FileDialogMode::directory,"manual export did not ask for a directory");complete=std::move(callback);return {};
        });
        iiFileProvider::native::TemporaryDirectory root(std::filesystem::current_path());check(root.isValid(),"test directory is unavailable");
        const auto source=std::filesystem::absolute(std::filesystem::path(__FILE__).parent_path().parent_path()/"resources/Appicon/Artboard 1.png");
        auto lease=std::make_shared<int>(1);good(manual->save({source,source},lease));
        complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});run();
        check(std::filesystem::is_regular_file(root.path()/"dreamscapes-canvas-1.png") &&
              std::filesystem::is_regular_file(root.path()/"dreamscapes-canvas-2.png") &&
              manual->status.get().find("Saved 2 of 2")!=std::string::npos,"manual export did not save both files");
        good(manual->save({source},lease));complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});run();
        check(manual->status.get().find("Saved 0 of 1")!=std::string::npos,"manual export overwrote an existing file");
        good(manual->save({source},lease));auto stale=complete;good(document->setReadOnly(true));
        stale(ii::gui::FileDialogSelection{.paths={root.path().string()}});
        check(tasks.empty() && !manual->busy.get(),"view-only mode failed to retire the export dialog");
        manual->close();manager->close();publication->close();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
