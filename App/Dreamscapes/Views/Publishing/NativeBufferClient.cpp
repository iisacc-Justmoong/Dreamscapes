#include "NativeBufferClient.h"
#include "NativeOAuthCallback.h"
#include <iiNetwork/Wire.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <regex>
#include <sstream>

namespace dreamscapes::publishing {
namespace {
using namespace ii::network::wire;
using ii::core::ErrorCode;
constexpr std::string_view scopes="account:read posts:read posts:write assets:write offline_access";
bool token(std::string_view value) {
    return !value.empty() && value.size()<=8192 && std::ranges::all_of(value,[](unsigned char c){return c>=0x21 && c<=0x7e;});
}
bool id(std::string_view value) {
    return !value.empty() && value.size()<=256 && std::ranges::all_of(value,[](unsigned char c){return c>=0x21 && c<=0x7e;});
}
bool configValid(const BufferClientConfig &config) {
    static const std::regex https(R"(^https://[A-Za-z0-9][A-Za-z0-9.-]*(?::[0-9]{1,5})?/[^?#\s]*$)");
    return token(config.clientId) && config.redirectUri.size()<=1024 && std::regex_match(config.redirectUri,https);
}
std::string percent(std::string_view value) {
    static constexpr char hex[]="0123456789ABCDEF";std::string out;
    for (unsigned char c:value) if ((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~') out+=char(c);
    else {out+='%';out+=hex[c>>4];out+=hex[c&15];}return out;
}
std::string base64(const unsigned char *data,std::size_t size,bool url=false) {
    std::string result(4*((size+2)/3),'\0');
    const auto count=EVP_EncodeBlock(reinterpret_cast<unsigned char *>(result.data()),data,static_cast<int>(size));
    if (count<0) return {};result.resize(static_cast<std::size_t>(count));
    if (url) {std::ranges::replace(result,'+','-');std::ranges::replace(result,'/','_');while (!result.empty()&&result.back()=='=') result.pop_back();}
    return result;
}
std::string base64(std::string_view value) {return base64(reinterpret_cast<const unsigned char *>(value.data()),value.size());}
bool hasScopes(std::string_view value) {
    std::istringstream input{std::string(value)};std::vector<std::string> found;
    for (std::string word;input>>word;) found.push_back(std::move(word));
    for (const auto required:{"account:read","posts:read","posts:write","assets:write","offline_access"})
        if (std::ranges::find(found,required)==found.end()) return false;
    return true;
}
ii::core::Result<Object> responseObject(const iiSocialIntegration::Response &response,bool mutation=false) {
    if (response.cancelled) return ii::core::fail(ErrorCode::failed,"Buffer request canceled");
    if (response.transportFailed) return ii::core::fail(ErrorCode::failed,mutation && response.mayHaveBeenSent?
        "Buffer may have received the request; check Buffer before retrying":"Cannot reach Buffer");
    if (response.status==429) return ii::core::fail(ErrorCode::failed,"Buffer rate limit reached; wait before retrying");
    if (response.status==401 || response.status==403) return ii::core::fail(ErrorCode::failed,"Buffer authorization or permissions are unavailable; reconnect the account");
    if (response.status<200 || response.status>=300 || response.body.size()>1024*1024)
        return ii::core::fail(ErrorCode::failed,"Buffer rejected the request");
    auto parsed=parse_json(response.body,1024*1024);
    if (!parsed || !parsed->get<Object>()) return ii::core::fail(ErrorCode::failed,"Buffer returned an invalid response");
    return object(*parsed);
}
ii::core::Result<BufferGrant> parseGrant(const iiSocialIntegration::Response &response,std::int64_t now) {
    auto parsed=responseObject(response);if (!parsed) return std::unexpected(parsed.error());
    const auto access=text(field(*parsed,"access_token")),refresh=text(field(*parsed,"refresh_token"));
    const auto kind=text(field(*parsed,"token_type")),scope=text(field(*parsed,"scope"));
    const auto expiry=number(field(*parsed,"expires_in"),-1);
    if (!token(access)||!token(refresh)||(kind!="Bearer"&&kind!="bearer")||!hasScopes(scope)||
        !std::isfinite(expiry)||expiry<1||expiry>367*86400 || now<0)
        return ii::core::fail(ErrorCode::failed,"Buffer did not grant the required permissions");
    return BufferGrant{access,refresh,scope,now+static_cast<std::int64_t>(expiry)};
}
iiSocialIntegration::Request form(std::string body) {
    iiSocialIntegration::Request request;request.method="POST";request.url="https://auth.buffer.com/token";
    request.headers.emplace_back("Content-Type","application/x-www-form-urlencoded");request.body=std::move(body);request.maxResponseBytes=65536;return request;
}
ii::core::Result<Object> graphql(const BufferGrant &grant,std::string query,Object variables,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    if (!token(grant.accessToken)) return ii::core::fail(ErrorCode::failed,"Connect Buffer first");
    iiSocialIntegration::Request request;request.method="POST";request.url="https://api.buffer.com";request.maxResponseBytes=1024*1024;
    request.headers={{"Content-Type","application/json"},{"Authorization","Bearer "+grant.accessToken}};
    request.body=json(Value(Object{{"query",Value(std::move(query))},{"variables",Value(std::move(variables))}}),1024*1024);
    iiSocialIntegration::Response response;try {response=transport.send(request,stop);} catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot reach Buffer");}
    auto parsed=responseObject(response);if (!parsed) return std::unexpected(parsed.error());
    if (!array(field(*parsed,"errors")).empty()) return ii::core::fail(ErrorCode::failed,"Buffer could not complete the request; check account permissions and channel settings");
    const auto &data=field(*parsed,"data");if (!data.get<Object>()) return ii::core::fail(ErrorCode::failed,"Buffer returned incomplete data");
    return object(data);
}
}
ii::core::Result<BufferAuthorization> beginBufferAuthorization(const BufferClientConfig &config) {
    if (!configValid(config)) return ii::core::fail(ErrorCode::unsupported,"Dreamscapes Buffer application registration is not configured");
    std::array<unsigned char,32> random{},digest{};unsigned int count=0;
    if (RAND_bytes(random.data(),int(random.size()))!=1) return ii::core::fail(ErrorCode::failed,"Cannot create Buffer authorization");
    auto verifier=base64(random.data(),random.size(),true);
    if (EVP_Digest(verifier.data(),verifier.size(),digest.data(),&count,EVP_sha256(),nullptr)!=1 || count!=digest.size() ||
        RAND_bytes(random.data(),int(random.size()))!=1) return ii::core::fail(ErrorCode::failed,"Cannot create Buffer authorization");
    auto state=base64(random.data(),random.size(),true);
    auto url="https://auth.buffer.com/auth?client_id="+percent(config.clientId)+"&redirect_uri="+percent(config.redirectUri)+
        "&response_type=code&scope="+percent(scopes)+"&state="+percent(state)+"&code_challenge="+
        percent(base64(digest.data(),digest.size(),true))+"&code_challenge_method=S256";
    return BufferAuthorization{config,std::move(verifier),std::move(state),std::move(url)};
}
ii::core::Result<BufferGrant> exchangeBufferAuthorization(const BufferAuthorization &pending,std::string_view callback,
    iiSocialIntegration::Transport &transport,std::int64_t now,std::stop_token stop) {
    if (!configValid(pending.config)||!token(pending.verifier)) return ii::core::fail(ErrorCode::invalid_argument,"Buffer authorization session expired");
    auto code=matchingOAuthCode(pending.config.redirectUri,pending.state,callback);
    if (!code) return ii::core::fail(ErrorCode::invalid_argument,"Buffer callback or authorization state does not match");
    auto request=form("grant_type=authorization_code&client_id="+percent(pending.config.clientId)+"&redirect_uri="+
        percent(pending.config.redirectUri)+"&code="+percent(*code)+"&code_verifier="+percent(pending.verifier));
    try {return parseGrant(transport.send(request,stop),now);} catch (...) {return ii::core::fail(ErrorCode::failed,"Buffer authorization failed; start again");}
}
ii::core::Result<BufferGrant> refreshBufferAuthorization(const BufferClientConfig &config,const BufferGrant &grant,
    iiSocialIntegration::Transport &transport,std::int64_t now,std::stop_token stop) {
    if (!configValid(config)||!token(grant.refreshToken)) return ii::core::fail(ErrorCode::invalid_argument,"Reconnect Buffer");
    auto request=form("grant_type=refresh_token&client_id="+percent(config.clientId)+"&refresh_token="+percent(grant.refreshToken));
    try {return parseGrant(transport.send(request,stop),now);} catch (...) {return ii::core::fail(ErrorCode::failed,"Buffer renewal failed; reconnect the account");}
}
std::optional<std::string> encodeBufferGrant(const BufferGrant &grant) {
    if (!token(grant.accessToken)||!token(grant.refreshToken)||!hasScopes(grant.scopes)||grant.expiresAt<=0) return {};
    auto result=json(Value(Object{{"accessToken",Value(grant.accessToken)},{"refreshToken",Value(grant.refreshToken)},
        {"scopes",Value(grant.scopes)},{"expiresAt",Value(double(grant.expiresAt))}}),65536);
    if (result.empty()) return {};return result;
}
std::optional<BufferGrant> decodeBufferGrant(std::string_view value) {
    auto parsed=parse_json(value,65536);if (!parsed || !parsed->get<Object>()) return {};
    const auto data=object(*parsed);const auto expiry=number(field(data,"expiresAt"),-1);
    if (!std::isfinite(expiry)||expiry<1||expiry>4102444800.0) return {};
    BufferGrant result{text(field(data,"accessToken")),text(field(data,"refreshToken")),text(field(data,"scopes")),static_cast<std::int64_t>(expiry)};
    return encodeBufferGrant(result)?std::optional<BufferGrant>(std::move(result)):std::nullopt;
}
ii::core::Result<std::vector<BufferOrganization>> bufferOrganizations(const BufferGrant &grant,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    auto data=graphql(grant,"query { account { id organizations { id name } } }",{},transport,stop);
    if (!data) return std::unexpected(data.error());
    const auto account=object(field(*data,"account"));std::vector<BufferOrganization> result;
    for (const auto &value:array(field(account,"organizations"))) {auto item=object(value);auto key=text(field(item,"id")),name=text(field(item,"name"));
        if (!id(key)||name.size()>1024 || result.size()>=500) return ii::core::fail(ErrorCode::failed,"Buffer returned invalid organizations");
        result.push_back({std::move(key),std::move(name)});}
    return result;
}
ii::core::Result<std::vector<BufferChannel>> bufferChannels(const BufferGrant &grant,std::string_view organizationId,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    if (!id(organizationId)) return ii::core::fail(ErrorCode::invalid_argument,"Choose a Buffer organization");
    auto data=graphql(grant,"query Channels($org: OrganizationId!) { channels(input: {organizationId: $org}) { id organizationId name displayName service type isDisconnected isLocked isQueuePaused hasActiveMemberDevice metadata { ... on InstagramMetadata { defaultToReminders } ... on TiktokMetadata { defaultToReminders } ... on YoutubeMetadata { defaultToReminders } } } }",
        {{"org",Value(std::string(organizationId))}},transport,stop);
    if (!data) return std::unexpected(data.error());std::vector<BufferChannel> result;
    for (const auto &value:array(field(*data,"channels"))) {auto item=object(value);BufferChannel channel;
        channel.id=text(field(item,"id"));channel.name=text(field(item,"displayName"));if (channel.name.empty()) channel.name=text(field(item,"name"));
        channel.service=text(field(item,"service"));channel.type=text(field(item,"type"));channel.disconnected=boolean(field(item,"isDisconnected"));
        channel.locked=boolean(field(item,"isLocked"));channel.queuePaused=boolean(field(item,"isQueuePaused"));
        channel.hasDevice=boolean(field(item,"hasActiveMemberDevice"));channel.defaultToReminders=boolean(field(object(field(item,"metadata")),"defaultToReminders"));
        if (!id(channel.id)||text(field(item,"organizationId"))!=organizationId || channel.name.size()>1024||channel.service.size()>128||result.size()>=1000)
            return ii::core::fail(ErrorCode::failed,"Buffer returned invalid channels");
        result.push_back(std::move(channel));}
    return result;
}
ii::core::Result<BufferAsset> bufferUploadImage(const BufferClientConfig &config,const BufferGrant &grant,std::string_view organizationId,
    const std::filesystem::path &path,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    if (!config.nativeUploadApproved) return ii::core::fail(ErrorCode::unsupported,"Buffer native media upload is awaiting provider confirmation");
    if (!token(grant.accessToken)||!id(organizationId)) return ii::core::fail(ErrorCode::invalid_argument,"Connect Buffer and select an organization");
    std::error_code error;const auto size=std::filesystem::file_size(path,error);const auto filename=path.filename().string();
    auto ext=path.extension().string();std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
    if (error || size==0 || size>10ULL*1024*1024 || filename.empty() || filename.size()>255 ||
        (ext!=".png"&&ext!=".jpg"&&ext!=".jpeg"&&ext!=".webp"))
        return ii::core::fail(ErrorCode::invalid_argument,"Buffer images must be supported files under 10 MiB");
    iiSocialIntegration::Request request;request.method="POST";request.url="https://uploads.buffer.com/uploads";request.maxResponseBytes=65536;
    request.headers={{"Authorization","Bearer "+grant.accessToken},{"Tus-Resumable","1.0.0"},{"Content-Type","application/offset+octet-stream"},
        {"Upload-Length",std::to_string(size)},{"Upload-Metadata","filename "+base64(filename)+",organizationId "+base64(organizationId)}};
    request.file=iiSocialIntegration::FileSlice{path,0,size};iiSocialIntegration::Response response;
    try {response=transport.send(request,stop);} catch (...) {return ii::core::fail(ErrorCode::failed,"Buffer upload failed");}
    auto data=responseObject(response);if (!data) return std::unexpected(data.error());
    auto assetId=text(field(*data,"id")),type=text(field(*data,"type")),status=text(field(*data,"status"));
    if (response.status!=201||!id(assetId)||type!="image"||status!="ready")
        return ii::core::fail(ErrorCode::failed,"Buffer did not return a ready image");
    return BufferAsset{std::move(assetId),std::move(type),{}};
}
bool bufferPlanSupported(const iiSocialIntegration::PublicationPlan &plan) noexcept {
    using iiSocialIntegration::Platform;
    if (!plan.ready() || !plan.scheduledAt.empty() || plan.posts.empty() || plan.posts.size()>100 || plan.posts.front().replyTo) return false;
    if (plan.posts.size()>1 && plan.platform!=Platform::X && plan.platform!=Platform::Threads && plan.platform!=Platform::Mastodon) return false;
    for (std::size_t i=1;i<plan.posts.size();++i) if (plan.posts[i].replyTo!=i-1) return false;
    return true;
}
BufferQueueResult bufferQueuePosts(const BufferGrant &grant,const BufferChannel &channel,const std::vector<BufferThreadPost> &posts,
    bool notification,bool aiAssisted,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    auto fail=[](std::string message,bool unknown=false) {return BufferQueueResult{false,unknown,{},{},std::move(message)};};
    if (!token(grant.accessToken)||!id(channel.id)||channel.locked||channel.disconnected||channel.queuePaused)
        return fail("Select a connected, unlocked Buffer channel with an active queue");
    const bool requiredReminder=(channel.service=="instagram"&&channel.type=="profile")||(channel.service=="facebook"&&channel.type=="group");
    if ((requiredReminder&&!notification)||(notification&&!channel.hasDevice))
        return fail(requiredReminder&&!notification?"This channel requires a Buffer notification":"A Buffer mobile notification device is required");
    if (notification && !requiredReminder && channel.service!="instagram" && channel.service!="tiktok" && channel.service!="youtube")
        return fail("This channel does not support notification delivery");
    if (posts.empty() || posts.size()>100 || (posts.size()>1 && channel.service!="twitter" &&
        channel.service!="threads" && channel.service!="mastodon")) return fail("This Buffer channel cannot preserve the reviewed thread");
    Array thread;Array firstAssets;
    for (const auto &post:posts) {
        if (post.text.size()>65536 || post.assets.size()>100) return fail("Post is too large for Buffer");
        Array items;for (const auto &asset:post.assets) {
            if (!id(asset.id)||asset.type!="image") return fail("Buffer image is not ready");
            Object image{{"id",Value(asset.id)}};
            if (!asset.altText.empty()) image.emplace("metadata",Value(Object{{"altText",Value(asset.altText)}}));
            items.emplace_back(Object{{"image",Value(std::move(image))}});
        }
        if (thread.empty()) firstAssets=items;
        thread.emplace_back(Object{{"text",Value(post.text)},{"assets",Value(std::move(items))}});
    }
    Object input{{"channelId",Value(channel.id)},{"text",Value(posts.front().text)},
        {"schedulingType",Value(notification?"notification":"automatic")},{"mode",Value("addToQueue")},
        {"needsApproval",Value(false)},{"aiAssisted",Value(aiAssisted)},{"assets",Value(std::move(firstAssets))}};
    // Buffer's general AI-assisted flag is distinct from a network's public
    // disclosure. Preserve the disclosure where Buffer documents that field.
    if (channel.service=="twitter" || (posts.size()>1 && (channel.service=="threads" || channel.service=="mastodon"))) {
        Object serviceMetadata;
        if (channel.service=="twitter") serviceMetadata.emplace("isAiGenerated",Value(aiAssisted));
        if (posts.size()>1) serviceMetadata.emplace("thread",Value(std::move(thread)));
        input.emplace("metadata",Value(Object{{channel.service,Value(std::move(serviceMetadata))}}));
    }
    else if (channel.service=="facebook") input.emplace("metadata",Value(Object{
        {"facebook",Value(Object{{"type",Value("post")}})}}));
    else if (channel.service=="instagram") {
        if (posts.front().assets.empty()) return fail("Instagram requires an image for this Buffer post");
        input.emplace("metadata",Value(Object{{"instagram",Value(Object{{"type",Value("post")},
            {"shouldShareToFeed",Value(true)},{"isAiGenerated",Value(aiAssisted)}})}}));
    }
    iiSocialIntegration::Request request;request.method="POST";request.url="https://api.buffer.com";request.maxResponseBytes=1024*1024;
    request.headers={{"Content-Type","application/json"},{"Authorization","Bearer "+grant.accessToken}};
    request.body=json(Value(Object{{"query",Value("mutation Create($input: CreatePostInput!) { createPost(input: $input) { __typename ... on PostActionSuccess { post { id status dueAt } } ... on MutationError { message } } }")},
        {"variables",Value(Object{{"input",Value(std::move(input))}})}}),1024*1024);
    if (request.body.empty()) return fail("Post is too large for Buffer");
    iiSocialIntegration::Response response;try {response=transport.send(request,stop);} catch (...) {return fail("Buffer result is unknown; check the queue before retrying",true);}
    if (response.transportFailed||response.cancelled) return fail(response.mayHaveBeenSent?"Buffer result is unknown; check the queue before retrying":"Cannot reach Buffer",response.mayHaveBeenSent);
    if (response.status>=500) return fail("Buffer result is unknown; check the queue before retrying",true);
    auto data=responseObject(response,true);if (!data) return fail(data.error().message);
    if (!array(field(*data,"errors")).empty()) return fail("Buffer could not create the post; check the queue and channel settings",true);
    const auto payload=object(field(object(field(*data,"data")),"createPost"));
    if (text(field(payload,"__typename"))!="PostActionSuccess") return fail("Buffer did not accept this post; check the channel settings and plan");
    const auto post=object(field(payload,"post"));auto postId=text(field(post,"id")),status=text(field(post,"status"));
    if (!id(postId)) return fail("Buffer returned an incomplete result; check the queue before retrying",true);
    std::string message;
    if (status=="scheduled") message=notification?"Queued in Buffer · a mobile reminder requires manual publishing":"Queued in Buffer · publication is pending";
    else if (status=="draft") message="Saved as a Buffer draft · not scheduled";
    else if (status=="needs_approval") message="Buffer approval required · not scheduled";
    else if (status=="error") message="Buffer reports a delivery error · check Buffer";
    else if (status=="sending") message="Buffer is processing the post · publication is pending";
    else if (status=="sent") message=notification?"Buffer reports sent · check the mobile reminder and publication":"Buffer reports the post was sent";
    else message="Buffer created the post · check its status in Buffer";
    return {true,false,std::move(postId),std::move(status),std::move(message)};
}
BufferQueueResult bufferQueuePost(const BufferGrant &grant,const BufferChannel &channel,std::string_view textValue,
    const std::vector<BufferAsset> &assets,bool notification,bool aiAssisted,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    return bufferQueuePosts(grant,channel,{{std::string(textValue),assets}},notification,aiAssisted,transport,stop);
}
std::string_view bufferPlatform(std::string_view service) noexcept {
    if (service=="twitter") return "x";
    for (const auto item:{"instagram","facebook","pinterest","threads","mastodon","linkedin","youtube"}) if (service==item) return item;
    return {};
}
}
