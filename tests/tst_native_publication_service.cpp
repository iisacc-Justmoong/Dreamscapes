#include "Dreamscapes/Views/Publishing/NativePublicationService.h"
#include "Dreamscapes/Views/Publishing/NativePublishingAccounts.h"
#include "Dreamscapes/Views/Publishing/NativePublishWorkspace.h"
#include "Dreamscapes/Native/NativeApplicationShell.h"
#ifdef DREAMSCAPES_PUBLICATION_WIDGET_TEST
#include "Dreamscapes/Views/Publishing/NativePublishWorkspaceView.h"
#include "Dreamscapes/Views/Preferences/NativePreferencesWorkspaceView.h"
#include <iiGUI/WidgetState.h>
#endif
#include <iiSDKCore>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool condition,const char *message) {if (!condition) throw std::runtime_error(message);}
void good(ii::core::Result<void> result) {if (!result) throw std::runtime_error(result.error().message);}
template<class T> T take(ii::core::Result<T> result) {if (!result) throw std::runtime_error(result.error().message);return std::move(*result);}
#ifdef DREAMSCAPES_PUBLICATION_WIDGET_TEST
ii::gui::Widget find(const std::shared_ptr<ii::gui::detail::WidgetState> &state,std::string_view id) {
    std::string available;
    for (const auto &node:take(state->snapshots())) {
        if (node.id==id || node.id.ends_with(std::string("/")+std::string(id))) return take(state->find(node.id));
        if (!node.id.empty()) available+=node.id+" ";
    }
    throw std::runtime_error("Missing widget "+std::string(id)+"; available: "+available);
}
#endif
struct FakeTransport final : iiSocialIntegration::Transport {
    int requests=0;
    int pins=0;std::string pinBody;
    iiSocialIntegration::Response send(const iiSocialIntegration::Request &request,std::stop_token) override {
        ++requests;
        if (request.url.ends_with("/api/v2/instance"))
            return {200,{},R"({"configuration":{"statuses":{"max_media_attachments":4,"max_characters":500}}})"};
        if (request.method=="POST" && request.url.ends_with("/api/v2/media")) {
            check(std::ranges::any_of(request.parts,[](const auto &part){return part.file.has_value();}),
                  "image bytes were not attached to the upload");
            return {200,{},R"({"id":"456"})"};
        }
        if (request.method=="POST" && request.url.ends_with("/api/v1/statuses"))
            return {200,{},R"({"id":"123","url":"https://example.social/@user/123"})"};
        if (request.method=="POST" && request.url=="https://api.pinterest.com/v5/pins") {
            ++pins;pinBody=request.body;return {200,{},R"({"id":"456"})"};
        }
        throw std::runtime_error("Unexpected request");
    }
};
}
int main() {
    try {
        using namespace dreamscapes::publishing;
        using namespace iiSocialIntegration;
#if defined(_WIN32)
        _putenv_s("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN","fixture-env-token");
        _putenv_s("DREAMSCAPES_PUBLISH_MASTODON_SCOPES","write:statuses,write:media");
#else
        setenv("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN","fixture-env-token",1);
        setenv("DREAMSCAPES_PUBLISH_MASTODON_SCOPES","write:statuses,write:media",1);
#endif
        check(clearLegacyPublicationEnvironment(),"legacy publishing secrets could not be cleared");
        check(!std::getenv("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN") ||
              !*std::getenv("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN"),
              "a deprecated publishing secret could be inherited by a worker");
        ii::runtime::EventLoop loop;
        std::vector<ii::runtime::Task> tasks;
        auto transport=std::make_shared<FakeTransport>();
        auto service=PublicationService::create(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},transport);
        check(!service->hasAccount("mastodon") && transport->requests==0,
              "an ambient publishing token enabled an account or contacted a provider");
#if defined(_WIN32)
        _putenv_s("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN","");
        _putenv_s("DREAMSCAPES_PUBLISH_MASTODON_SCOPES","");
#else
        unsetenv("DREAMSCAPES_PUBLISH_MASTODON_ACCESS_TOKEN");
        unsetenv("DREAMSCAPES_PUBLISH_MASTODON_SCOPES");
#endif
        {
            using namespace ii::network::wire;
            Object local{{"provider",Value("mastodon")},{"credentialOwner",Value("user")},
                {"accessToken",Value("fixture-local-token")},{"instanceUrl",Value("https://mastodon.social")},
                {"scopes",Value(Array{Value("write:statuses"),Value("write:media")})},
                {"clientSecret",Value("do-not-save-this")},{"refreshToken",Value("do-not-save-either")}};
            const auto raw=json(Value(local));
            auto canonical=canonicalLocalPublishingGrant("mastodon",raw);
            check(canonical && canonical->find("do-not-save")==std::string::npos,
                  "local grant was not accepted or persisted unrelated secrets");
            local["credentialOwner"]=Value("operator");
            check(!canonicalLocalPublishingGrant("mastodon",json(Value(local))),"operator-owned app was accepted as user-owned");
            local["credentialOwner"]=Value("user");
            check(!canonicalLocalPublishingGrant("threads",json(Value(local))) &&
                  !canonicalLocalPublishingGrant("youtube",json(Value(local))) &&
                  !canonicalLocalPublishingGrant("mastodon",std::string(65537,'x')),
                  "mismatched, YouTube, or oversized local grant was accepted");
            Object xLocal{{"provider",Value("x")},{"credentialOwner",Value("user")},{"accessToken",Value("fixture")},
                {"scopes",Value(Array{Value("tweet.read"),Value("tweet.write"),Value("users.read")})}};
            check(!canonicalLocalPublishingGrant("x",json(Value(xLocal))),"billable X use was accepted without explicit consent");
            xLocal["allowBillableRequests"]=Value(true);
            check(!canonicalLocalPublishingGrant("x",json(Value(xLocal))),"X automatic publishing bypassed the manual route");
            Account yt;yt.accessToken="fixture";
            check(!service->configure("youtube",yt),"YouTube automatic publishing was enabled before policy review");

            auto prefs=dreamscapes::preferences::WorkspaceModel::create({{"Integration","Integration"}});
            good(prefs->setIntegrationTargets({{"mastodon","Mastodon"},{"youtube","YouTube"}}));
            auto localService=PublicationService::create(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},transport);
            bool present=true;
            auto manager=PublishingAccounts::create(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},
                prefs,localService,[&](std::string_view provider) -> iisacc::accounts::native::SecretResult {
                    using Result=iisacc::accounts::native::SecretResult;
                    if (provider=="mastodon" && present) return {Result::Status::found,raw};
                    return {Result::Status::not_found,{}};
                });
            for (auto &task:tasks) task();tasks.clear();(void)loop.poll();
            check(localService->hasAccount("mastodon") && !localService->hasAccount("youtube"),
                  "local grant was not loaded on startup or YouTube was enabled");
            present=false;
            good(prefs->integrations.get()[0]->requestLogin());
            for (auto &task:tasks) task();tasks.clear();(void)loop.poll();
            check(!localService->hasAccount("mastodon") && prefs->status.get().find("--publishing-import")!=std::string::npos &&
                  !prefs->integrations.get()[1]->requestLogin(),"reload did not remove the old grant or prevent YouTube setup");
            manager->close();localService->close();
        }
        Account account;account.accessToken="fixture-token";account.instanceUrl="https://example.social";account.scopes={"write:statuses","write:media"};
        good(service->configure("mastodon",account));
        check(service->hasAccount("mastodon") && !service->hasAccount("x"),"configured accounts were not tracked");
        ReviewSource source;source.post.text="Hello";
        auto plan=planPublication(Platform::Mastodon,source);
        check(plan.ready(),"test plan is invalid");
        auto lease=std::make_shared<int>(42);std::weak_ptr<int> retained=lease;
        good(service->submit({{"mastodon",plan}},lease));lease.reset();
        check(service->busy.get() && tasks.size()==1 && transport->requests==0,"publishing did not defer to the worker");
        check(!retained.expired(),"publication did not retain its media lease");
        tasks.front()();tasks.clear();(void)loop.poll();
        const auto result=service->outcomes.get();
        check(!service->busy.get() && result && result->size()==1 && result->front().published &&
              result->front().postId=="123" && transport->requests==3,"provider outcome did not reach the owner");
        check(retained.expired(),"completed publication retained its media lease");
        check(service->status.get().find("fixture-token")==std::string::npos,"credential appeared in status");
        Account missingScope=account;missingScope.scopes.clear();good(service->configure("mastodon",missingScope));
        good(service->submit({{"mastodon",plan}},{}));tasks.front()();tasks.clear();(void)loop.poll();
        check(transport->requests==3 && !service->outcomes.get()->front().published,
              "invalid grant reached the network or appeared successful");
        service->close();
        auto shell=dreamscapes::native::NativeApplicationShell::create("<svg xmlns=\"http://www.w3.org/2000/svg\"/>");
        good(shell->connectPublication(loop,[&](ii::runtime::Task task){tasks.push_back(std::move(task));return true;},
                                       {{"mastodon",account}},transport));
        auto preferenceRows=shell->preferencesWorkspace()->integrations.get();
        auto mastodon=std::ranges::find_if(preferenceRows,[](const auto &row){return row->id=="mastodon";});
        check(preferenceRows.size()==9 && mastodon!=preferenceRows.end() && (*mastodon)->status.get()=="Account configured" &&
              !(*mastodon)->loginEnabled.get(),"Integration did not project the actual publication account without inventing a login service");
        Account second=account;check(!shell->publicationService()->configure("threads",std::move(second)),"Threads bypassed its manual route");
        auto threads=std::ranges::find_if(preferenceRows,[](const auto &row){return row->id=="threads";});
        check(threads!=preferenceRows.end() && (*threads)->status.get().find("Manual")!=std::string::npos, "Integration did not show the manual route");
        auto connected=shell->publicationService();auto document=shell->documentSession();
        iiSharedCanvas::Document canvas;canvas.extent={8,8};
        canvas.publicationMetadata=iiSharedCanvas::PublicationMetadata{.description="Hello"};
        good(document->attach(canvas,"publish.iisc"));
        auto workspace=shell->publishingWorkspace();
        auto imageSource=source;
        const auto image=std::filesystem::path(__FILE__).parent_path().parent_path()/"resources/Appicon/Artboard 1.png";
        check(std::filesystem::is_regular_file(image),"publication image fixture is missing");
        imageSource.post.media.push_back({MediaKind::Image,image,{},"image/png","Canvas"});
        good(workspace->setTargetIncluded("mastodon",true));good(workspace->setReviewSource(imageSource));
        check(workspace->canPublish.get(),"configured selected target did not enable Publish");
        const auto revision=document->revision.get();
#ifdef DREAMSCAPES_PUBLICATION_WIDGET_TEST
        using ii::network::wire::Array;
        using ii::network::wire::Object;
        using ii::network::wire::Value;
        Object approvedGrant{{"status",Value("ready")},{"provider",Value("mastodon")},
            {"accessToken",Value("fixture-secret")},{"instanceUrl",Value("https://mastodon.social")},
            {"scopes",Value(Array{Value("write:statuses"),Value("write:media")})}};
        auto approved=decodePublishingGrant(approvedGrant,"mastodon");
        check(approved && approved->accessToken=="fixture-secret" && approved->instanceUrl=="https://mastodon.social",
              "an approved, scoped publishing grant was not accepted");
        auto wrongOrigin=approvedGrant;wrongOrigin["instanceUrl"]=Value("https://mastodon.social@evil.invalid");
        auto missingGrantedScope=approvedGrant;missingGrantedScope["scopes"]=Value(Array{Value("write:statuses")});
        auto expired=approvedGrant;expired["expiresAt"]=Value(1);
        auto invalidExpiry=approvedGrant;invalidExpiry["expiresAt"]=Value("not-a-timestamp");
        check(!decodePublishingGrant(wrongOrigin,"mastodon") && !decodePublishingGrant(missingGrantedScope,"mastodon") &&
              !decodePublishingGrant(expired,"mastodon") && !decodePublishingGrant(invalidExpiry,"mastodon") &&
              !decodePublishingGrant(approvedGrant,"threads"),
              "an unsafe, expired or mismatched publishing grant was accepted");
        Object xGrant{{"status",Value("ready")},{"provider",Value("x")},{"accessToken",Value("fixture")},
            {"scopes",Value(Array{Value("tweet.read"),Value("tweet.write"),Value("users.read")})}};
        check(!decodePublishingGrant(xGrant,"x"),"X was accepted without per-user billable consent");
        xGrant["allowBillableRequests"]=Value(true);
        check(!decodePublishingGrant(xGrant,"x"),"X automatic publishing bypassed the manual route");
        Object boardGrant{{"status",Value("ready")},{"provider",Value("pinterest")},{"accessToken",Value("fixture")},
            {"scopes",Value(Array{Value("pins:write"),Value("boards:read")})},{"targetId",Value("invalid")}};
        check(!decodePublishingGrant(boardGrant,"pinterest"),"an invalid Pinterest board was accepted");
        boardGrant["targetId"]=Value("1234");
        check(bool(decodePublishingGrant(boardGrant,"pinterest")),"a confirmed Pinterest board was rejected");
        ii::gui::detail::WidgetFrameHooks hooks;hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        auto preferences=shell->preferencesWorkspace();good(preferences->select("Integration"));
        auto preferenceState=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        auto preferenceRoot=take(preferenceState->content_host({},"preferencesRoot",{1200,900}));
        good(preferenceRoot.set_content([&](ii::gui::WidgetBuilder &builder){return dreamscapes::preferences::buildWorkspace(builder,{},preferences);}));
        (void)take(preferenceState->drawing_snapshot({1200,900}));
        check(!take(find(preferenceState,"integrationLogin").snapshot()).enabled,
              "unavailable sign-in was offered as working");
        std::string loginRequested;
        preferences->setIntegrationLoginHandler([&](std::string id)->ii::core::Result<void> {loginRequested=std::move(id);return {};});
        (void)take(preferenceState->drawing_snapshot({1200,900}));
        auto loginRow=std::ranges::find_if(preferences->integrations.get(),[](const auto &item){return item->id=="mastodon";});
        check(loginRow!=preferences->integrations.get().end(),"Mastodon row is unavailable");
        good((*loginRow)->requestLogin());
        check(!loginRequested.empty(),"the Integration row did not invoke its injected login action");
        preferences->setPinterestSetupHandlers(
            [](std::string,std::string,std::string)->ii::core::Result<void>{return {};},
            [](std::string)->ii::core::Result<void>{return {};},
            [](int)->ii::core::Result<void>{return {};});
        std::string copiedCallback;
        preferences->setPinterestCallbackHandlers(
            []()->ii::core::Result<std::string>{return std::string("http://127.0.0.1:12345/oauth/pinterest");},
            [&](std::string_view value)->ii::core::Result<void>{copiedCallback=value;return {};});
        good(preferences->showIntegrationSetup("pinterest"));
        (void)take(preferenceState->drawing_snapshot({1200,900}));
        good(find(preferenceState,"pinterestPrepareCallback").activate());
        check(preferences->integrationDeviceCallback.get() && preferences->integrationRedirect.get().find("127.0.0.1")!=std::string::npos,
              "the callback setup button did not update the form");
        (void)take(preferenceState->drawing_snapshot({1200,900}));
        good(find(preferenceState,"pinterestCopyCallback").activate());
        check(copiedCallback==preferences->integrationRedirect.get(),"the callback copy action used the wrong URL");
        preferences->cancelIntegrationSetup();preferences->setPinterestCallbackHandlers({},{});preferences->setPinterestSetupHandlers({},{},{});
        preferences->setIntegrationLoginHandler({});preferenceState->close();
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        good(workspace->setStage(3));
        auto root=take(state->content_host({},"root",{1200,900}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return buildWorkspace(builder,{},workspace);}));
        (void)take(state->drawing_snapshot({1200,900}));
        good(find(state,"publishAction").activate());
#else
        good(workspace->publish());
#endif
        check(!workspace->canPublish.get() && tasks.size()==1,"Publish did not start the worker");
        tasks.front()();tasks.clear();(void)loop.poll();
        auto row=std::ranges::find_if(workspace->targets.get(),[](const auto &item){return item->id=="mastodon";});
        check(row!=workspace->targets.get().end() && (*row)->resultStatus.get()=="Published" &&
              document->revision.get()==revision && transport->requests==7,
              "workspace did not present the provider result or modified the IISC");
        good(workspace->setTargetIncluded("x",true));
        check(!workspace->canPublish.get(),"a target without a grant was enabled");
        Account x;x.accessToken="fixture-x";x.allowBillableRequests=true;
        check(!connected->configure("x",x) && !workspace->canPublish.get(),"manual X target enabled automatic publishing");
        good(workspace->setTargetIncluded("x",false));
        Account invalid=account;invalid.scopes.clear();good(connected->configure("mastodon",std::move(invalid)));
        good(workspace->publish());tasks.front()();tasks.clear();(void)loop.poll();
        check(transport->requests==7 && connected->outcomes.get()->size()==1,
              "invalid target did not prevent the batch from contacting providers");
        const auto &firstFailure=connected->outcomes.get()->front();
        check(!shell->notifications()->empty() && !firstFailure.published &&
              shell->notifications()->current().find(firstFailure.id+": ")==0 &&
              shell->notifications()->current().find("fixture-token")==std::string::npos,
              "failed provider outcome did not reach the notification safely");
        good(workspace->setTargetIncluded("mastodon",false));
        Account pinterest;pinterest.accessToken="fixture-pin";pinterest.targetId="1234";pinterest.scopes={"pins:write","boards:read"};
        good(connected->configure("pinterest",pinterest));good(workspace->select("pinterest"));
        auto pinSource=imageSource;pinSource.post.media.push_back(pinSource.post.media.front());pinSource.post.media.push_back(pinSource.post.media.front());
        pinSource.post.media[1].altText="Chosen second Pin";
        good(workspace->setReviewSource(std::move(pinSource)));good(workspace->setTargetIncluded("pinterest",true));
        auto pins=workspace->plannedPostViews.get();
        check(pins.size()==3 && pins[1]->isPin && !workspace->canPublish.get(),"unselected Pins were eligible to publish");
#ifdef DREAMSCAPES_PUBLICATION_WIDGET_TEST
        (void)take(state->drawing_snapshot({1200,900}));
        check(bool(find(state,"publishSelectPin").snapshot()),"Pinterest review did not show individual Pin choices");
#endif
        good(pins[1]->choosePin(true));check(workspace->canPublish.get(),"explicit Pin selection did not enable the selected Pin");
        good(connected->configure("pinterest",pinterest));
        check(!workspace->canPublish.get() && !pins[1]->choosePin(true),"changing an account retained a stale Pin selection");
        pins=workspace->plannedPostViews.get();good(pins[1]->choosePin(true));
        good(workspace->publish());tasks.front()();tasks.clear();(void)loop.poll();
        check(transport->pins==1 && transport->pinBody.find("Chosen second Pin")!=std::string::npos,
              "Pinterest publishing sent an unselected Pin or lost the selected Pin metadata");
        good(workspace->editDescription("Changed after review"));
        check(!workspace->canPublish.get() && !pins[1]->choosePin(true),"a source edit retained a stale Pin selection");
#ifdef DREAMSCAPES_PUBLICATION_WIDGET_TEST
        state->close();
#endif
        shell->disconnectPublication();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
