#include "Dreamscapes/Views/Publishing/NativeBufferClient.h"
#include "Dreamscapes/Views/Publishing/NativeBufferIntegration.h"
#include "Dreamscapes/Views/Publishing/NativePublishMedia.h"
#include "Dreamscapes/Views/Preferences/NativePreferencesWorkspace.h"
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include <iiNetwork/Wire.h>
#include <iiFileProvider>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace dreamscapes::publishing;
using namespace ii::network::wire;
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
template<class T> T take(ii::core::Result<T> value) {if (!value) throw std::runtime_error(value.error().message);return std::move(*value);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
std::int64_t now() {return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
struct Fake final : iiSocialIntegration::Transport {
    int calls=0;bool wrongOrg=false,rate=false,unknown=false,graphError=false,missingScope=false;
    std::string postStatus="scheduled",lastBody;
    iiSocialIntegration::Response send(const iiSocialIntegration::Request &request,std::stop_token) override {
        ++calls;
        if (request.url=="https://auth.buffer.com/token") {
            check(request.method=="POST" && request.body.find("client_secret")==std::string::npos,"public client sent a secret");
            if (request.body.find("grant_type=authorization_code")!=std::string::npos)
                check(request.body.find("code_verifier=")!=std::string::npos,"token exchange omitted PKCE");
            return {200,{},missingScope?R"({"access_token":"secret-access","refresh_token":"secret-refresh","token_type":"Bearer","expires_in":3600,"scope":"account:read"})":
                R"({"access_token":"secret-access","refresh_token":"secret-refresh","token_type":"Bearer","expires_in":3600,"scope":"account:read posts:read posts:write assets:write offline_access"})"};
        }
        if (request.url=="https://uploads.buffer.com/uploads") {
            check(request.method=="POST" && request.file.has_value(),"Buffer media did not stream a file");
            check(std::ranges::any_of(request.headers,[](const auto &h){return h.first=="Tus-Resumable" && h.second=="1.0.0";}),"tus header missing");
            check(std::ranges::any_of(request.headers,[](const auto &h){return h.first=="Upload-Metadata" && h.second.find("organizationId b3JnLTE=")!=std::string::npos;}),"upload organization missing");
            return {201,{},R"({"id":"asset-1","type":"image","status":"ready"})"};
        }
        check(request.url=="https://api.buffer.com" && request.method=="POST","unexpected Buffer endpoint");
        if (request.body.find("createPost")!=std::string::npos) {
            lastBody=request.body;
            if (rate) return {429,{},"{}"};
            if (unknown) {iiSocialIntegration::Response response;response.transportFailed=true;response.mayHaveBeenSent=true;return response;}
            if (graphError) return {200,{},R"({"errors":[{"message":"secret server detail"}]})"};
            check(request.body.find("asset-1")!=std::string::npos && request.body.find("alt text")!=std::string::npos &&
                  request.body.find("addToQueue")!=std::string::npos,"queue mutation lost the image or alt text");
            return {200,{},"{\"data\":{\"createPost\":{\"__typename\":\"PostActionSuccess\",\"post\":{\"id\":\"post-1\",\"status\":\""+postStatus+"\"}}}}"};
        }
        if (request.body.find("organizations")!=std::string::npos)
            return {200,{},R"({"data":{"account":{"id":"account-1","organizations":[{"id":"org-1","name":"Studio"}]}}})"};
        if (request.body.find("channels")!=std::string::npos)
            return {200,{},wrongOrg?R"({"data":{"channels":[{"id":"chan-1","organizationId":"org-OTHER","name":"one","service":"twitter","type":"profile"}]}})":
                R"({"data":{"channels":[{"id":"chan-1","organizationId":"org-1","name":"one","displayName":"X One","service":"twitter","type":"profile","isDisconnected":false,"isLocked":false,"isQueuePaused":false,"hasActiveMemberDevice":true}]}})"};
        throw std::runtime_error("unexpected GraphQL operation");
    }
};
struct ManualFrameExecutor final : iiSharedCanvas::FrameRenderExecutor {
    void post(std::function<void()> task) override {tasks.push_back(std::move(task));}
    std::size_t maxConcurrency() const noexcept override {return 1;}
    std::vector<std::function<void()>> tasks;
};
std::string stateFromUrl(std::string_view url) {
    const auto pos=url.find("&state=");check(pos!=url.npos,"state missing");url.remove_prefix(pos+7);
    const auto end=url.find('&');return std::string(url.substr(0,end));
}
}
int main() {
    try {
        BufferClientConfig config{"public-client","https://example.com/buffer/callback",true,true};Fake transport;
        check(!beginBufferAuthorization({}),"unregistered Buffer client was accepted");
        check(!beginBufferAuthorization({"client","http://127.0.0.1/callback",true}),"non HTTPS callback was accepted");
        auto pending=take(beginBufferAuthorization(config));
        check(pending.url.find("code_challenge_method=S256")!=std::string::npos && pending.url.find(pending.verifier)==std::string::npos,
              "PKCE challenge leaked the verifier or was absent");
        const auto callback=config.redirectUri+"?code=single-use-code&state="+pending.state;
        auto before=transport.calls;
        check(!exchangeBufferAuthorization(pending,config.redirectUri+"?code=abc&state=wrong",transport,now()) && transport.calls==before,
              "mismatched state reached the token endpoint");
        check(!exchangeBufferAuthorization(pending,callback+"&code=twice",transport,now()) && transport.calls==before,
              "duplicate callback parameter was accepted");
        transport.missingScope=true;check(!exchangeBufferAuthorization(pending,callback,transport,now()),"missing permission was accepted");
        transport.missingScope=false;auto grant=take(exchangeBufferAuthorization(pending,callback,transport,now()));
        auto encoded=encodeBufferGrant(grant);check(encoded && decodeBufferGrant(*encoded),"Buffer grant failed protected-store round trip");
        auto organizations=take(bufferOrganizations(grant,transport));check(organizations.size()==1 && organizations[0].id=="org-1","organizations missing");
        auto channels=take(bufferChannels(grant,"org-1",transport));check(channels.size()==1 && channels[0].id=="chan-1","channels missing");
        transport.wrongOrg=true;check(!bufferChannels(grant,"org-1",transport),"channel from another organization accepted");transport.wrongOrg=false;
        const std::filesystem::path path=std::filesystem::path(DREAMSCAPES_TEST_RESOURCES)/"test/buffer-image.png";
        std::ifstream publicConfig(std::filesystem::path(DREAMSCAPES_TEST_RESOURCES)/"Buffer/public-client.json");
        const std::string publicConfigText((std::istreambuf_iterator<char>(publicConfig)),std::istreambuf_iterator<char>());
        const auto publicData=parse_json(publicConfigText,65536);
        check(publicData && !text(field(*publicData,"clientId")).empty() &&
              text(field(*publicData,"redirectUri")).starts_with("https://") &&
              publicConfigText.find("clientSecret")==std::string::npos,"public client configuration is invalid");
        std::ifstream callbackTemplate(std::filesystem::path(DREAMSCAPES_TEST_RESOURCES)/"Buffer/oauth-callback.html");
        const std::string page((std::istreambuf_iterator<char>(callbackTemplate)),std::istreambuf_iterator<char>());
        check(callbackTemplate.is_open() && page.find("no-referrer")!=std::string::npos &&
              page.find("default-src 'none'")!=std::string::npos && page.find("<script")==std::string::npos &&
              page.find("<img")==std::string::npos,"callback template allows external resources or referrer leakage");
        before=transport.calls;auto blocked=config;blocked.nativeUploadApproved=false;
        check(!bufferUploadImage(blocked,grant,"org-1",path,transport) && transport.calls==before,"unconfirmed native upload was sent");
        auto asset=take(bufferUploadImage(config,grant,"org-1",path,transport));asset.altText="alt text";
        auto queued=bufferQueuePost(grant,channels[0],"hello",{asset},false,true,transport);
        check(queued.accepted && queued.postId=="post-1" && queued.message.find("pending")!=std::string::npos &&
              queued.message.find("published")==std::string::npos,"queue accepted was confused with publication");
        auto request=parse_json(transport.lastBody,1024*1024);check(bool(request),"invalid queue request");
        auto input=object(field(object(field(*request,"variables")),"input"));
        auto metadata=object(field(input,"metadata"));
        check(boolean(field(object(field(metadata,"twitter")),"isAiGenerated")),"X AI disclosure was lost");
        iiSocialIntegration::PublicationPlan threadPlan;threadPlan.posts.resize(2);threadPlan.posts[1].replyTo=0;
        check(bufferPlanSupported(threadPlan),"a consecutive X reply chain was rejected");
        threadPlan.posts[1].replyTo.reset();check(!bufferPlanSupported(threadPlan),"independent posts became a thread");
        threadPlan.posts[1].replyTo=0;threadPlan.platform=iiSocialIntegration::Platform::Facebook;
        check(!bufferPlanSupported(threadPlan),"unsupported platform thread was accepted");
        threadPlan.platform=iiSocialIntegration::Platform::X;threadPlan.posts[0].replyTo=0;
        check(!bufferPlanSupported(threadPlan),"a thread root replying to another post was accepted");
        BufferAsset replyAsset=asset;replyAsset.altText="reply alt text";
        const std::vector<BufferThreadPost> thread{{"root",{asset}},{"reply",{replyAsset}}};
        before=transport.calls;
        check(bufferQueuePosts(grant,channels[0],thread,false,true,transport).accepted && transport.calls==before+1,
              "a thread was not sent in one mutation");
        request=parse_json(transport.lastBody,1024*1024);input=object(field(object(field(*request,"variables")),"input"));
        metadata=object(field(input,"metadata"));const auto twitter=object(field(metadata,"twitter"));
        const auto parts=array(field(twitter,"thread"));
        check(parts.size()==2 && text(field(input,"text"))=="root" && text(field(parts[0],"text"))=="root" &&
              text(field(parts[1],"text"))=="reply" && boolean(field(twitter,"isAiGenerated")),"thread text, order or disclosure was lost");
        const auto replyImages=array(field(parts[1],"assets"));
        check(replyImages.size()==1 && text(field(object(field(object(field(replyImages[0],"image")),"metadata")),"altText"))=="reply alt text",
              "thread attachment or alt text was moved or lost");
        auto facebook=channels[0];facebook.service="facebook";facebook.type="page";
        before=transport.calls;check(!bufferQueuePosts(grant,facebook,thread,false,false,transport).accepted && transport.calls==before,
              "unsupported channel sent a thread");
        for (const auto service:{"threads","mastodon"}) {
            auto channel=channels[0];channel.service=service;
            check(bufferQueuePosts(grant,channel,thread,false,false,transport).accepted,"supported thread channel failed");
            request=parse_json(transport.lastBody,1024*1024);input=object(field(object(field(*request,"variables")),"input"));
            check(array(field(object(field(object(field(input,"metadata")),service)),"thread")).size()==2,
                  "thread was placed under the wrong channel metadata");
        }
        check(bufferQueuePost(grant,facebook,"hello",{asset},false,false,transport).accepted,"Facebook request failed");
        request=parse_json(transport.lastBody,1024*1024);input=object(field(object(field(*request,"variables")),"input"));
        check(text(field(object(field(object(field(input,"metadata")),"facebook")),"type"))=="post","Facebook post type missing");
        auto instagram=channels[0];instagram.service="instagram";instagram.type="business";
        check(bufferQueuePost(grant,instagram,"hello",{asset},false,true,transport).accepted,"Instagram request failed");
        request=parse_json(transport.lastBody,1024*1024);input=object(field(object(field(*request,"variables")),"input"));
        auto instagramMetadata=object(field(object(field(input,"metadata")),"instagram"));
        check(text(field(instagramMetadata,"type"))=="post" && boolean(field(instagramMetadata,"shouldShareToFeed")) &&
              boolean(field(instagramMetadata,"isAiGenerated")),"Instagram post settings or AI disclosure missing");
        transport.postStatus="draft";auto draft=bufferQueuePost(grant,channels[0],"hello",{asset},false,false,transport);
        check(draft.accepted && draft.message.find("not scheduled")!=std::string::npos,"draft was reported as queued");
        transport.postStatus="needs_approval";auto approval=bufferQueuePost(grant,channels[0],"hello",{asset},false,false,transport);
        check(approval.accepted && approval.message.find("approval")!=std::string::npos,"approval requirement was reported as queued");
        transport.postStatus="scheduled";
        transport.rate=true;before=transport.calls;auto limited=bufferQueuePost(grant,channels[0],"hello",{asset},false,false,transport);
        check(!limited.accepted && !limited.unknown && transport.calls==before+1,"rate limit was retried or treated as sent");transport.rate=false;
        transport.unknown=true;before=transport.calls;auto ambiguous=bufferQueuePost(grant,channels[0],"hello",{asset},false,false,transport);
        check(!ambiguous.accepted && ambiguous.unknown && transport.calls==before+1,"ambiguous mutation was not held for reconciliation");transport.unknown=false;
        transport.graphError=true;auto graph=bufferQueuePost(grant,channels[0],"hello",{asset},false,false,transport);
        check(graph.unknown && graph.message.find("secret server detail")==std::string::npos,"GraphQL errors were misreported or leaked");transport.graphError=false;
        BufferChannel personal=channels[0];personal.service="instagram";personal.type="profile";personal.hasDevice=false;
        before=transport.calls;check(!bufferQueuePost(grant,personal,"hello",{asset},true,false,transport).accepted && transport.calls==before,
              "notification queued without an active device");
        check(bufferPlatform("twitter")=="x" && bufferPlatform("pixiv").empty(),"Buffer platform mapping is wrong");

        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> tasks;
        auto submit=[&](ii::runtime::Task task) {tasks.push_back(std::move(task));return true;};
        auto run=[&] {auto batch=std::move(tasks);tasks.clear();for (auto &task:batch) task();(void)loop.poll();};
        auto prefs=dreamscapes::preferences::WorkspaceModel::create({{"Integration","Integration"}});
        auto document=dreamscapes::native::DocumentSession::create();
        iiSharedCanvas::Document canvas;canvas.extent={2,2};canvas.timeline.frameCount=1;
        canvas.assets.emplace_back(iiSharedCanvas::RasterAsset{"pixels",makeRasterLayer(2,2,0xff123456)});
        canvas.layers.emplace_back(iiSharedCanvas::StaticBitmapLayer{{"paint","Paint"},iiSharedCanvas::StaticSource{"pixels"}});
        good(document->attach(canvas,"buffer-fixture.iisc"));
        auto workspace=WorkspaceModel::create(document);good(workspace->select("x"));
        std::map<std::string,std::string> store;std::string opened;
        auto read=[&](std::string_view key)->iisacc::accounts::native::SecretResult {
            const auto it=store.find(std::string(key));return it==store.end()?iisacc::accounts::native::SecretResult{}:
                iisacc::accounts::native::SecretResult{iisacc::accounts::native::SecretResult::Status::found,it->second};};
        auto write=[&](std::string_view key,std::string_view value){store[std::string(key)]=std::string(value);return true;};
        auto open=[&](std::string_view url)->ii::core::Result<void>{opened=url;return {};};
        auto fake=std::make_shared<Fake>();
        auto unavailableConfig=config;unavailableConfig.callbackReady=false;
        auto unavailable=BufferIntegration::create(loop,submit,prefs,workspace,read,write,open,unavailableConfig,fake);run();
        good(prefs->select("Integration"));good(prefs->showBufferSetup());
        check(!prefs->beginBufferSetup() && opened.empty(),"undeployed callback opened authorization");
        unavailable->close();prefs->cancelIntegrationSetup();
        auto service=BufferIntegration::create(loop,submit,prefs,workspace,read,write,open,config,fake);run();
        good(prefs->select("Integration"));good(prefs->showBufferSetup());good(prefs->beginBufferSetup());
        check(opened.starts_with("https://auth.buffer.com/auth?"),"Buffer browser authorization not opened");
        (void)prefs->integrationCode.set(config.redirectUri+"?code=ok&state="+stateFromUrl(opened));
        good(prefs->finishBufferSetup());run();run();
        check(!store["buffer"].empty() && prefs->bufferOrganizations.get().size()==1,"account connection did not save or load organizations");
        check(prefs->bufferStatus.get().find("secret-")==std::string::npos,"secret leaked into UI");
        good(prefs->chooseBufferOrganization(0));run();check(prefs->bufferChannels.get().size()==1,"Buffer channels not projected");
        good(prefs->chooseBufferChannel(0));check(prefs->bufferChannelIndex.get()==0,"explicit channel choice not retained");
        auto renderer=std::make_shared<ManualFrameExecutor>();
        auto media=PublicationMediaModel::create(document,loop,renderer);
        auto prepared=std::make_shared<PreparedPublicationMedia>();
        iiSocialIntegration::Media mediaInput;mediaInput.localFile=path;mediaInput.altText="alt text";
        prepared->source.post.media.push_back(std::move(mediaInput));
        (void)media->prepared.set(prepared);workspace->setMediaModel(media);
        check(workspace->canPublishToBuffer.get(),"reviewed Buffer post was not enabled");
        good(workspace->select("facebook"));
        check(!workspace->canPublishToBuffer.get(),"a mismatched Buffer channel enabled sending");
        good(workspace->select("x"));
        check(workspace->canPublishToBuffer.get(),"matching the Buffer channel did not restore sending");
        good(workspace->publishToBuffer());run();
        check(workspace->bufferStatus.get().find("Queued in Buffer")!=std::string::npos && store["buffer-pending"].empty(),
              "reviewed image was not handed to the selected Buffer queue");
        auto threadMedia=std::make_shared<PreparedPublicationMedia>();
        for (int i=0;i<5;++i) {
            iiSocialIntegration::Media image;image.localFile=path;image.altText="alt text "+std::to_string(i);
            threadMedia->source.post.media.push_back(std::move(image));
        }
        (void)media->prepared.set(threadMedia);
        check(workspace->plan().posts.size()==2 && workspace->canPublishToBuffer.get(),"reviewed image thread was not enabled");
        before=fake->calls;good(workspace->publishToBuffer());run();
        check(fake->calls==before+7 && workspace->bufferStatus.get().find("Queued in Buffer")!=std::string::npos,
              "reviewed image thread did not upload five images and use one mutation");
        request=parse_json(fake->lastBody,1024*1024);input=object(field(object(field(*request,"variables")),"input"));
        const auto reviewedParts=array(field(object(field(object(field(input,"metadata")),"twitter")),"thread"));
        check(reviewedParts.size()==2 && array(field(reviewedParts[0],"assets")).size()==4 &&
              array(field(reviewedParts[1],"assets")).size()==1,"reviewed media grouping was not preserved");
        const auto lastImage=array(field(reviewedParts[1],"assets"));
        check(text(field(object(field(object(field(lastImage[0],"image")),"metadata")),"altText"))=="alt text 4",
              "reviewed thread alt text was not preserved");
        fake->unknown=true;good(workspace->publishToBuffer());run();
        check(store["buffer-pending"]=="pending" && !workspace->canPublishToBuffer.get(),
              "uncertain submission did not durably block replay");
        service->close();
        auto restored=BufferIntegration::create(loop,submit,prefs,workspace,read,write,open,config,fake);run();
        check(prefs->bufferStatus.get().find("Check the Buffer queue")!=std::string::npos,"unfinished submission did not survive restart");
        good(prefs->acknowledgeBufferQueue());check(store["buffer-pending"].empty(),"confirmation did not clear pending marker");
        restored->close();workspace->setMediaModel({});media->close();return 0;
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
