#include "NativeMastodonAuthorization.h"
#include <iiNetwork/Wire.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <regex>
#include <sstream>
#include <vector>

namespace dreamscapes::publishing {
namespace {
using ii::core::ErrorCode;
using namespace ii::network::wire;
constexpr std::string_view outOfBand="urn:ietf:wg:oauth:2.0:oob";
// `profile` is the least-privileged way to verify the user token on 4.3+.
constexpr std::string_view scopes="profile write:statuses write:media";
std::string encode(std::string_view value) {
    static constexpr char hex[]="0123456789ABCDEF";std::string out;
    for (unsigned char c:value) {
        if ((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.' || c=='~') out+=char(c);
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
std::string base64url(const unsigned char *data,std::size_t size) {
    std::string value(4*((size+2)/3),'\0');
    const auto length=EVP_EncodeBlock(reinterpret_cast<unsigned char *>(value.data()),data,static_cast<int>(size));
    if (length<0) return {};
    value.resize(static_cast<std::size_t>(length));
    std::ranges::replace(value,'+','-');std::ranges::replace(value,'/','_');
    while (!value.empty() && value.back()=='=') value.pop_back();return value;
}
bool cleanSecret(std::string_view value) {
    return !value.empty() && value.size()<=8192 &&
        std::ranges::all_of(value,[](unsigned char c){return c>=0x21 && c<=0x7e;});
}
bool validOrigin(std::string_view value) {
    static const std::regex pattern(R"(^https://[A-Za-z0-9][A-Za-z0-9.-]*(?::[0-9]{1,5})?$)");
    return value.size()<=512 && std::regex_match(value.begin(),value.end(),pattern);
}
bool validRedirect(std::string_view value) {
    static const std::regex loopback(R"(^http://127\.0\.0\.1:[0-9]{1,5}/oauth/mastodon$)");
    return value==outOfBand || std::regex_match(value.begin(),value.end(),loopback);
}
std::optional<Object> responseObject(const iiSocialIntegration::Response &response) {
    if (response.transportFailed || response.cancelled || response.status<200 || response.status>=300 || response.body.size()>65536) return {};
    auto parsed=parse_json(response.body,65536);if (!parsed) return {};
    auto value=parsed->get<Object>();if (!value) return {};return value->get();
}
iiSocialIntegration::Request form(std::string url,std::string body) {
    iiSocialIntegration::Request request;request.method="POST";request.url=std::move(url);
    request.headers.emplace_back("Content-Type","application/x-www-form-urlencoded");
    request.body=std::move(body);request.maxResponseBytes=65536;return request;
}
}
ii::core::Result<MastodonAuthorization> beginMastodonAuthorization(std::string_view input,
    iiSocialIntegration::Transport &transport,std::stop_token stop,std::string_view callback) {
    std::string instance(input);if (instance.ends_with('/')) instance.pop_back();
    if (!validOrigin(instance)) return ii::core::fail(ErrorCode::invalid_argument,"Enter an HTTPS server origin without a path or account name");
    std::string redirect(callback.empty()?outOfBand:callback);
    if (!validRedirect(redirect)) return ii::core::fail(ErrorCode::invalid_argument,"Invalid Mastodon callback address");
    // Older servers may silently ignore PKCE. Require an advertised version
    // that supports S256 before sending the user to an authorization page.
    iiSocialIntegration::Request info;info.url=instance+"/api/v2/instance";info.maxResponseBytes=65536;
    std::optional<Object> instanceInfo;try {instanceInfo=responseObject(transport.send(info,stop));} catch (...) {}
    if (!instanceInfo) return ii::core::fail(ErrorCode::failed,"Cannot verify the Mastodon server version");
    const auto version=text(field(*instanceInfo,"version"));std::smatch match;
    static const std::regex versionPattern(R"(^([0-9]{1,3})\.([0-9]{1,3})(?:\..*)?$)");
    if (!std::regex_match(version,match,versionPattern)) return ii::core::fail(ErrorCode::unsupported,"The server did not advertise a supported Mastodon version");
    const auto major=std::stoi(match[1].str()),minor=std::stoi(match[2].str());
    if (major<4 || (major==4 && minor<3)) return ii::core::fail(ErrorCode::unsupported,"Mastodon 4.3 or newer is required for PKCE");
    std::array<unsigned char,32> random{},digest{};
    if (RAND_bytes(random.data(),static_cast<int>(random.size()))!=1)
        return ii::core::fail(ErrorCode::failed,"Cannot create an authorization verifier");
    auto verifier=base64url(random.data(),random.size());unsigned int digestSize=0;
    if (verifier.empty() || EVP_Digest(verifier.data(),verifier.size(),digest.data(),&digestSize,EVP_sha256(),nullptr)!=1 || digestSize!=digest.size())
        return ii::core::fail(ErrorCode::failed,"Cannot create an authorization challenge");
    if (RAND_bytes(random.data(),static_cast<int>(random.size()))!=1)
        return ii::core::fail(ErrorCode::failed,"Cannot create authorization state");
    auto state=base64url(random.data(),random.size());
    auto request=form(instance+"/api/v1/apps","client_name=Dreamscapes&redirect_uris="+encode(redirect)+
        "&scopes="+encode(scopes)+"&website="+encode("https://iisacc.com"));
    std::optional<Object> response;
    try {response=responseObject(transport.send(request,stop));} catch (...) {}
    if (!response) return ii::core::fail(ErrorCode::failed,"The server could not register an application");
    auto client=text(field(*response,"client_id")),secret=text(field(*response,"client_secret"));
    if (!cleanSecret(client) || !cleanSecret(secret))
        return ii::core::fail(ErrorCode::failed,"The server returned invalid application credentials");
    auto url=instance+"/oauth/authorize?response_type=code&client_id="+encode(client)+"&redirect_uri="+encode(redirect)+
        "&scope="+encode(scopes)+"&state="+encode(state)+"&code_challenge="+encode(base64url(digest.data(),digest.size()))+"&code_challenge_method=S256";
    return MastodonAuthorization{std::move(instance),std::move(client),std::move(secret),std::move(verifier),std::move(url),std::move(redirect),std::move(state)};
}
ii::core::Result<std::string> finishMastodonAuthorization(const MastodonAuthorization &pending,std::string_view code,
    iiSocialIntegration::Transport &transport,std::stop_token stop) {
    if (!validOrigin(pending.instance) || !cleanSecret(pending.clientId) || !cleanSecret(pending.clientSecret) ||
        !cleanSecret(pending.verifier) || !cleanSecret(code) || !validRedirect(pending.redirect))
        return ii::core::fail(ErrorCode::invalid_argument,"Authorization code or session is invalid");
    auto request=form(pending.instance+"/oauth/token","grant_type=authorization_code&client_id="+encode(pending.clientId)+
        "&client_secret="+encode(pending.clientSecret)+"&redirect_uri="+encode(pending.redirect)+"&code="+encode(code)+
        "&code_verifier="+encode(pending.verifier));
    std::optional<Object> response;
    try {response=responseObject(transport.send(request,stop));} catch (...) {}
    if (!response) return ii::core::fail(ErrorCode::failed,"Authorization could not be completed; start again");
    const auto token=text(field(*response,"access_token"));
    const auto tokenType=text(field(*response,"token_type"));
    if (!cleanSecret(token) || (tokenType!="Bearer" && tokenType!="bearer"))
        return ii::core::fail(ErrorCode::failed,"The server returned an invalid access token");
    std::istringstream input(text(field(*response,"scope")));std::vector<std::string> granted;
    for (std::string scope;input>>scope;) granted.push_back(std::move(scope));
    if (std::ranges::find(granted,"write")==granted.end() &&
        (std::ranges::find(granted,"write:statuses")==granted.end() || std::ranges::find(granted,"write:media")==granted.end()))
        return ii::core::fail(ErrorCode::failed,"The required publishing permissions were not granted");
    // Canonicalize a broad write grant into the two scopes required by the
    // publisher; this does not expand the authority of the provider token.
    Array scopeValues{Value("write:statuses"),Value("write:media")};
    if (std::ranges::find(granted,"profile")!=granted.end() ||
        std::ranges::find(granted,"read:accounts")!=granted.end() || std::ranges::find(granted,"read")!=granted.end())
        scopeValues.emplace_back("profile");
    Object grant{{"status",Value("ready")},{"provider",Value("mastodon")},{"credentialOwner",Value("user")},
        {"accessToken",Value(token)},{"instanceUrl",Value(pending.instance)},{"scopes",Value(std::move(scopeValues))}};
    auto result=json(Value(std::move(grant)),65536);
    if (result.empty()) return ii::core::fail(ErrorCode::failed,"Cannot prepare the local publishing grant");
    return result;
}
}
