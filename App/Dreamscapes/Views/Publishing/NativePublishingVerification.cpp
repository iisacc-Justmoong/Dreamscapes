#include "NativePublishingVerification.h"
#include <iiNetwork/Wire.h>
#include <algorithm>
#include <regex>

namespace dreamscapes::publishing {
namespace {
using ii::network::wire::field;
using ii::network::wire::object;
using ii::network::wire::parse_json;
using ii::network::wire::text;

bool has(const iiSocialIntegration::Account &account,std::string_view scope) {
    return std::ranges::find(account.scopes,scope)!=account.scopes.end();
}
bool cleanToken(std::string_view token) {
    return !token.empty() && token.size()<=8192 &&
        std::ranges::all_of(token,[](unsigned char c){return c>=0x21 && c<=0x7e;});
}
bool origin(std::string_view input) {
    static const std::regex pattern(R"(^https://[A-Za-z0-9][A-Za-z0-9.-]*(?::[0-9]{1,5})?$)");
    return input.size()<=512 && std::regex_match(input.begin(),input.end(),pattern);
}
bool board(std::string_view input) {
    return !input.empty() && input.size()<=32 &&
        std::ranges::all_of(input,[](char c){return c>='0' && c<='9';});
}
PublishingVerification unavailable(std::string message) {
    return {ConnectionCheck::unavailable,PublishingCheck::unknown,std::move(message)};
}
}
PublishingVerification verifyPublishingAccount(std::string_view provider,const iiSocialIntegration::Account &account,
    iiSocialIntegration::Transport &transport,std::chrono::system_clock::time_point now,std::stop_token stop) {
    if (stop.stop_requested()) return unavailable("Check cancelled · publishing eligibility unknown");
    if (provider!="mastodon" && provider!="pinterest")
        return {ConnectionCheck::notConnected,PublishingCheck::manualOnly,"Manual publishing · API check unavailable"};
    if (!cleanToken(account.accessToken) || (account.expiresAt && *account.expiresAt<=now) ||
        (provider=="mastodon" && !origin(account.instanceUrl)) || (provider=="pinterest" && !board(account.targetId)))
        return {ConnectionCheck::notConnected,PublishingCheck::unknown,"Connection missing or expired · reconnect"};
    const bool profile=has(account,"profile") || has(account,"read:accounts") || has(account,"read");
    const bool write=provider=="mastodon"?(has(account,"write") ||
        (has(account,"write:statuses") && has(account,"write:media"))):
        (has(account,"pins:write") && has(account,"boards:read"));
    iiSocialIntegration::Request request;
    request.url=provider=="pinterest"?"https://api.pinterest.com/v5/boards/"+account.targetId:
        account.instanceUrl+(profile?"/api/v1/accounts/verify_credentials":"/api/v1/apps/verify_credentials");
    request.headers.emplace_back("Authorization","Bearer "+account.accessToken);
    request.maxResponseBytes=65536;
    iiSocialIntegration::Response response;
    try {response=transport.send(request,stop);} catch (...) {return unavailable("Provider unreachable · publishing eligibility unknown");}
    if (response.cancelled || response.transportFailed || response.responseLimitExceeded || response.responseSinkFailed)
        return unavailable("Provider unreachable · publishing eligibility unknown");
    if (response.status==401) return {ConnectionCheck::denied,PublishingCheck::unknown,"Authorization rejected · reconnect to check publishing"};
    if (response.status==403) return {ConnectionCheck::denied,PublishingCheck::unknown,"Provider denied the check · publishing eligibility unknown"};
    if (response.status==404 && provider=="pinterest")
        return {ConnectionCheck::denied,PublishingCheck::unknown,"Board unavailable · choose a board or reconnect"};
    if (response.status==429) return unavailable("Provider rate limited · try checking again");
    if (response.status<200 || response.status>=300 || response.body.size()>65536)
        return unavailable("Provider check unavailable · publishing eligibility unknown");
    auto parsed=parse_json(response.body,65536);
    if (!parsed) return unavailable("Unexpected provider response · publishing eligibility unknown");
    const auto &data=object(*parsed);const auto identifier=text(field(data,"id"));
    if (identifier.empty() || (provider=="pinterest" && identifier!=account.targetId))
        return unavailable("Unexpected provider response · publishing eligibility unknown");
    const auto publishing=write?PublishingCheck::scopesRecorded:PublishingCheck::missingScopes;
    if (provider=="mastodon" && !profile)
        return {ConnectionCheck::tokenOnly,publishing,write?
            "Token accepted · user unverified; write scopes recorded":"Token accepted · user unverified; write scopes missing"};
    if (provider=="mastodon") return {ConnectionCheck::verified,publishing,write?
        "Account verified · write scopes recorded; publishing not tested":"Account verified · publishing scopes missing"};
    return {ConnectionCheck::verified,publishing,write?
        "Board accessible · write scope recorded; publishing not tested":"Board accessible · publishing scopes missing"};
}
}
