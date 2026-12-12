#include "NativePinterestAuthorization.h"
#include "NativeOAuthCallback.h"
#include <iiNetwork/Wire.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <regex>
#include <set>
#include <sstream>

namespace dreamscapes::publishing {
namespace {
using ii::core::ErrorCode;
using namespace ii::network::wire;
std::string encode(std::string_view value) {
    static constexpr char hex[]="0123456789ABCDEF";std::string out;
    for (unsigned char c:value) {
        if ((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_' || c=='.' || c=='~') out+=char(c);
        else {out+='%';out+=hex[c>>4];out+=hex[c&15];}
    } return out;
}
std::string base64(std::string_view bytes) {
    std::string result(4*((bytes.size()+2)/3),'\0');
    auto size=EVP_EncodeBlock(reinterpret_cast<unsigned char *>(result.data()),reinterpret_cast<const unsigned char *>(bytes.data()),static_cast<int>(bytes.size()));
    if (size<0) return {};result.resize(static_cast<std::size_t>(size));return result;
}
bool clean(std::string_view value,std::size_t max=8192) {
    return !value.empty() && value.size()<=max && std::ranges::all_of(value,[](unsigned char c){return c>=0x21 && c<=0x7e;});
}
bool redirectValid(std::string_view value) {
    // The user controls this registered callback. No query or fragment is
    // accepted, so the returned code and state can be matched unambiguously.
    static const std::regex pattern(R"(^(https://[A-Za-z0-9][A-Za-z0-9.-]*(?::[0-9]{1,5})?|http://(?:localhost|127\.0\.0\.1)(?::[0-9]{1,5})?)(?:/[A-Za-z0-9._~!$&'()*+,;=:@%/-]*)?$)");
    return value.size()<=2048 && std::regex_match(value.begin(),value.end(),pattern);
}
std::int64_t now() {return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
std::optional<Object> responseObject(const iiSocialIntegration::Response &response) {
    if (response.transportFailed || response.cancelled || response.status<200 || response.status>=300 || response.body.size()>1024*1024) return {};
    auto parsed=parse_json(response.body,1024*1024);if (!parsed) return {};
    auto value=parsed->get<Object>();if (!value) return {};return value->get();
}
iiSocialIntegration::Request tokenRequest(std::string_view client,std::string_view secret,std::string body) {
    iiSocialIntegration::Request request;request.method="POST";request.url="https://api.pinterest.com/v5/oauth/token";
    request.headers={{"Content-Type","application/x-www-form-urlencoded"},{"Authorization","Basic "+base64(std::string(client)+":"+std::string(secret))}};
    request.body=std::move(body);request.maxResponseBytes=65536;return request;
}
std::optional<std::string> callbackCode(const PinterestAuthorization &pending,std::string_view callback) {
    return matchingOAuthCode(pending.redirect,pending.state,callback);
}
std::optional<Object> applyToken(Object grant,const Object &token) {
    const auto access=text(field(token,"access_token")),refresh=text(field(token,"refresh_token"));
    const auto type=text(field(token,"token_type"));const auto expiry=number(field(token,"expires_in"),-1);
    if (!clean(access) || (type!="bearer" && type!="Bearer") || !std::isfinite(expiry) || expiry<1 || expiry>367.0*86400) return {};
    if (!refresh.empty() && !clean(refresh)) return {};
    grant["accessToken"]=Value(access);grant["expiresAt"]=Value(static_cast<std::int64_t>(now()+expiry));
    if (!refresh.empty()) grant["refreshToken"]=Value(refresh);
    const auto scopeText=text(field(token,"scope"));
    if (!scopeText.empty()) {
        std::string normalized=scopeText;std::ranges::replace(normalized,',',' ');std::istringstream input(normalized);
        Array scopes;for (std::string scope;input>>scope;) scopes.emplace_back(scope);grant["scopes"]=Value(std::move(scopes));
    }
    const auto values=array(field(grant,"scopes"));bool pins=false,boards=false;
    for (const auto &value:values) {pins|=text(value)=="pins:write";boards|=text(value)=="boards:read";}
    if (!pins || !boards || !clean(text(field(grant,"refreshToken")))) return {};
    return grant;
}
}
ii::core::Result<PinterestAuthorization> beginPinterestAuthorization(std::string client,std::string secret,std::string redirect) {
    if (!clean(client,1024) || client.find(':')!=client.npos || !clean(secret,4096) || !redirectValid(redirect))
        return ii::core::fail(ErrorCode::invalid_argument,"Enter your app ID, secret, and exact registered callback URL");
    std::array<unsigned char,32> random{};
    if (RAND_bytes(random.data(),static_cast<int>(random.size()))!=1) return ii::core::fail(ErrorCode::failed,"Cannot create authorization state");
    auto state=base64(std::string_view(reinterpret_cast<const char *>(random.data()),random.size()));
    std::ranges::replace(state,'+','-');std::ranges::replace(state,'/','_');while (!state.empty() && state.back()=='=') state.pop_back();
    auto url="https://www.pinterest.com/oauth/?client_id="+encode(client)+"&redirect_uri="+encode(redirect)+
        "&response_type=code&scope="+encode("boards:read,pins:write")+"&state="+encode(state);
    return PinterestAuthorization{std::move(client),std::move(secret),std::move(redirect),std::move(state),std::move(url)};
}
bool matchesPinterestCallback(const PinterestAuthorization &pending,std::string_view callback) {
    return callbackCode(pending,callback).has_value();
}
ii::core::Result<PinterestAuthorizationResult> finishPinterestAuthorization(const PinterestAuthorization &pending,std::string_view callback,
    iiSocialIntegration::Transport &transport,std::stop_token stop) {
    auto code=callbackCode(pending,callback);
    if (!code) return ii::core::fail(ErrorCode::invalid_argument,"The callback URL or authorization state does not match; start again");
    auto request=tokenRequest(pending.clientId,pending.clientSecret,"grant_type=authorization_code&code="+encode(*code)+"&redirect_uri="+encode(pending.redirect));
    std::optional<Object> response;try {response=responseObject(transport.send(request,stop));} catch (...) {}
    if (!response) return ii::core::fail(ErrorCode::failed,"Pinterest authorization failed; start again");
    Object grant{{"status",Value("ready")},{"provider",Value("pinterest")},{"credentialOwner",Value("user")},
        {"clientId",Value(pending.clientId)},{"clientSecret",Value(pending.clientSecret)}};
    auto applied=applyToken(std::move(grant),*response);
    if (!applied) return ii::core::fail(ErrorCode::failed,"Pinterest did not grant the required permissions or refresh token");
    std::vector<PinterestBoard> boards;std::set<std::string> seen;std::string bookmark;
    for (unsigned page=0;page<10;++page) {
        iiSocialIntegration::Request list;list.url="https://api.pinterest.com/v5/boards?page_size=250";
        if (!bookmark.empty()) list.url+="&bookmark="+encode(bookmark);
        list.headers.emplace_back("Authorization","Bearer "+text(field(*applied,"accessToken")));list.maxResponseBytes=1024*1024;
        std::optional<Object> data;try {data=responseObject(transport.send(list,stop));} catch (...) {}
        if (!data) return ii::core::fail(ErrorCode::failed,"Pinterest boards could not be loaded");
        for (const auto &item:array(field(*data,"items"))) {
            const auto board=object(item);const auto id=text(field(board,"id")),name=text(field(board,"name"));
            if (!id.empty() && id.size()<=256 && !name.empty() && name.size()<=1024 &&
                std::ranges::all_of(id,[](char c){return c>='0' && c<='9';}) && seen.insert(id).second) boards.push_back({id,name});
        }
        bookmark=text(field(*data,"bookmark"));if (bookmark.empty()) break;
        if (!clean(bookmark,2048) || page==9) return ii::core::fail(ErrorCode::failed,"Too many Pinterest boards to display");
    }
    if (boards.empty()) return ii::core::fail(ErrorCode::failed,"No accessible Pinterest board was found");
    auto serialized=json(Value(std::move(*applied)),65536);
    if (serialized.empty()) return ii::core::fail(ErrorCode::failed,"Cannot prepare the local authorization");
    return PinterestAuthorizationResult{std::move(serialized),std::move(boards)};
}
ii::core::Result<std::string> refreshPinterestAuthorization(std::string_view saved,iiSocialIntegration::Transport &transport,std::stop_token stop) {
    auto parsed=parse_json(saved,65536);if (!parsed) return ii::core::fail(ErrorCode::invalid_argument,"Invalid local authorization");
    auto grant=object(*parsed);const auto client=text(field(grant,"clientId")),secret=text(field(grant,"clientSecret")),refresh=text(field(grant,"refreshToken"));
    if (text(field(grant,"provider"))!="pinterest" || text(field(grant,"credentialOwner"))!="user" ||
        !clean(client,1024) || client.find(':')!=client.npos || !clean(secret,4096) || !clean(refresh))
        return ii::core::fail(ErrorCode::invalid_argument,"Pinterest authorization cannot be refreshed");
    auto request=tokenRequest(client,secret,"grant_type=refresh_token&refresh_token="+encode(refresh));
    std::optional<Object> response;try {response=responseObject(transport.send(request,stop));} catch (...) {}
    if (!response) return ii::core::fail(ErrorCode::failed,"Pinterest authorization could not be refreshed");
    auto applied=applyToken(std::move(grant),*response);if (!applied) return ii::core::fail(ErrorCode::failed,"Pinterest returned an invalid refreshed authorization");
    auto result=json(Value(std::move(*applied)),65536);
    if (result.empty()) return ii::core::fail(ErrorCode::failed,"Cannot prepare the refreshed authorization");return result;
}
}
