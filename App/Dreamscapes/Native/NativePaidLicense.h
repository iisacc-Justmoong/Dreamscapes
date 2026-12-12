#pragma once

#include <iiAccountManager/Licensing/LicenseManager.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dreamscapes::native {

// Result of checking the server's signed SOC-4 decision. A missing or invalid
// token never grants access. A trial requires a signed account-bound expiry;
// an unsigned local record is migration evidence only.
enum class PaidLicenseState { unavailable, notOwned, trial, granted, restricted };
struct PaidLicenseDecision final {
    PaidLicenseState state = PaidLicenseState::unavailable;
    std::int64_t expiresAt = 0;
    std::string code;
    std::string subject;
    std::int64_t trialEndsAt = 0;
};

// The caller supplies the verified-device binding, current wall time and
// trusted public keys. No network or persistent state is accessed. The return
// deadline is the earlier of the signed verification and annual paid period.
[[nodiscard]] PaidLicenseDecision verifyPaidLicense(
    std::string_view token, std::string_view device, std::string_view edition,
    std::string_view version, std::int64_t now,
    const std::vector<iisacc::licensing::owned::TrustedKey>& keys,
    std::string_view accountSubject = {});
}
