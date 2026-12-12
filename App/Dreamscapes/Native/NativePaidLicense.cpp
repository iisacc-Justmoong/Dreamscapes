#include "NativePaidLicense.h"
#include <iiNetwork/Wire.h>
#include <openssl/evp.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <memory>
#include <optional>

namespace dreamscapes::native {
namespace {
using namespace ii::network::wire;

std::optional<std::string> decode(std::string_view encoded) {
    if (encoded.empty() || encoded.find('=') != encoded.npos) return {};
    auto bytes = unbase64(encoded, true);
    if (!bytes) return {};
    auto canonical = base64(*bytes);
    while (!canonical.empty() && canonical.back() == '=') canonical.pop_back();
    std::ranges::replace(canonical, '+', '-');
    std::ranges::replace(canonical, '/', '_');
    return canonical == encoded ? bytes : std::nullopt;
}

// The service emits ISO 8601 UTC timestamps with optional fractional seconds.
// Invalid dates, unsupported offsets and trailing input fail closed.
std::optional<std::int64_t> timestamp(const Value& value) {
    const auto input = text(value);
    if (input.size() < 20 || input[4] != '-' || input[7] != '-' ||
        input[10] != 'T' || input[13] != ':' || input[16] != ':' || input.back() != 'Z') return {};
    auto part = [&](std::size_t begin, std::size_t size) -> std::optional<int> {
        int n = 0;
        const auto result = std::from_chars(input.data() + begin, input.data() + begin + size, n);
        if (result.ec != std::errc{} || result.ptr != input.data() + begin + size) return {};
        return n;
    };
    auto year = part(0,4), month = part(5,2), day = part(8,2),
         hour = part(11,2), minute = part(14,2), second = part(17,2);
    if (!year || !month || !day || !hour || !minute || !second ||
        *year < 1970 || *hour > 23 || *minute > 59 || *second > 59) return {};
    if (input.size() > 20) {
        if (input[19] != '.' || input.size() == 21 ||
            !std::ranges::all_of(std::string_view(input).substr(20,input.size()-21),
                                 [](char c) { return c >= '0' && c <= '9'; })) return {};
    }
    const std::chrono::year_month_day date{std::chrono::year(*year),
        std::chrono::month(static_cast<unsigned>(*month)), std::chrono::day(static_cast<unsigned>(*day))};
    if (!date.ok()) return {};
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::sys_days(date).time_since_epoch()).count() + *hour*3600 + *minute*60 + *second;
}

bool signatureValid(std::string_view message, std::string_view signature, std::string_view key) {
    if (key.size()!=32 || signature.size()!=64) return false;
    std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> publicKey(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,
            reinterpret_cast<const unsigned char*>(key.data()),key.size()),EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    return publicKey && context && EVP_DigestVerifyInit(context.get(),nullptr,nullptr,nullptr,publicKey.get())==1 &&
        EVP_DigestVerify(context.get(),reinterpret_cast<const unsigned char*>(signature.data()),signature.size(),
            reinterpret_cast<const unsigned char*>(message.data()),message.size())==1;
}
}

PaidLicenseDecision verifyPaidLicense(std::string_view token, std::string_view device,
    std::string_view edition, std::string_view version, std::int64_t now,
    const std::vector<iisacc::licensing::owned::TrustedKey>& keys,std::string_view accountSubject) {
    const auto invalid = [] { return PaidLicenseDecision{PaidLicenseState::unavailable,0,"invalid_verification"}; };
    if (token.empty() || token.size()>16384 || device.size()!=64 || now<=0) return invalid();
    const auto a=token.find('.'), b=a==token.npos ? a : token.find('.',a+1);
    if (a==token.npos || b==token.npos || token.find('.',b+1)!=token.npos) return invalid();
    auto headerBytes=decode(token.substr(0,a)), payloadBytes=decode(token.substr(a+1,b-a-1)), sig=decode(token.substr(b+1));
    if (!headerBytes || !payloadBytes || !sig) return invalid();
    auto header=parse_json(*headerBytes,16384), payload=parse_json(*payloadBytes,16384);
    if (!header || !payload || text(field(*header,"alg"))!="EdDSA" ||
        text(field(*header,"typ"))!="IISACC-LICENSE-VERIFY") return invalid();
    const auto kid=text(field(*header,"kid"));
    const auto key=std::ranges::find_if(keys,[&](const auto& item) {return item.id==kid;});
    if (key==keys.end() || !signatureValid(token.substr(0,b),*sig,key->public_key)) return invalid();
    const auto issued=timestamp(field(*payload,"verifiedAt")), valid=timestamp(field(*payload,"validUntil"));
    if (number(field(*payload,"v"))!=2 || text(field(*payload,"iss"))!="https://iisacc.com" ||
        text(field(*payload,"aud"))!="society" || text(field(*payload,"productId"))!="dreamscapes" ||
        text(field(*payload,"deviceId"))!=device || text(field(*payload,"edition"))!=edition ||
        text(field(*payload,"appVersion"))!=version || !issued || !valid || *issued>now+300 ||
        *valid<=*issued || *valid-*issued>7*86400 || now>=*valid) return invalid();
    const auto decision=text(field(*payload,"decision"));
    const auto reason=text(field(*payload,"restrictedReason"));
    const auto signedSubject=text(field(*payload,"accountSubject"));
    if (!signedSubject.empty() && (accountSubject.empty() || signedSubject!=accountSubject)) return invalid();
    if (decision=="not_owned" && reason=="not_owned") {
        if (signedSubject.empty() || accountSubject.empty()) return {PaidLicenseState::unavailable,0,"trial_sync_required"};
        const auto& trial=field(*payload,"accountTrial");
        const auto expiry=timestamp(field(trial,"expiresAt"));
        const auto closed=field(trial,"closed").get<bool>();
        const auto dot=version.find('.');
        int major=-1;
        if (dot==version.npos) return invalid();
        const auto parsed=std::from_chars(version.data(),version.data()+dot,major);
        if (parsed.ec!=std::errc{} || parsed.ptr!=version.data()+dot ||
            number(field(trial,"majorVersion"),-1)!=major || !expiry || !closed ||
            *expiry>*issued+30*86400+300)
            return {PaidLicenseState::unavailable,0,"trial_sync_required"};
        if (closed->get() || *expiry<=now)
            return {PaidLicenseState::restricted,*valid,"trial_expired",signedSubject};
        return {PaidLicenseState::trial,std::min(*valid,*expiry),"trial_active",signedSubject,*expiry};
    }
    if (decision!="licensed" || reason!="none")
        return {PaidLicenseState::restricted,*valid,reason.empty()?"license_restricted":reason};
    const auto& license=field(*payload,"license");
    const auto type=text(field(license,"license_type")), scope=text(field(license,"license_scope"));
    const auto dot=version.find('.');
    if (dot==version.npos || scope!=std::string(version.substr(0,dot))+".x")
        return {PaidLicenseState::restricted,*valid,"major_not_covered"};
    if (type=="one_time") return {PaidLicenseState::granted,*valid,"licensed"};
    if (type!="annual") return invalid();
    const auto paid=timestamp(field(license,"paid_through"));
    if (!paid) return invalid();
    // The server explicitly keeps a past-due subscription active during
    // dunning. A stale pre-expiry token has no such signed exception.
    if (text(field(license,"status_reason"))=="past_due")
        return {PaidLicenseState::granted,*valid,"licensed"};
    if (*paid<=now) return {PaidLicenseState::restricted,*valid,"annual_expired"};
    return {PaidLicenseState::granted,std::min(*valid,*paid),"licensed"};
}
}
