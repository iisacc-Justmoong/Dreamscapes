#pragma once
#include "NativeLaunchLicense.h"
#include <iiAccountManager/BrowserSession.h>
#include <iiAccountManager/SocietySession.h>
#include <cstdint>
#include <functional>
#include <memory>

namespace dreamscapes::native {
// The factory receives only legacy migration evidence. A trial is granted
// solely by an account-bound signed decision from the supplied probe.
using AccountLicenseProbeFactory = std::function<std::shared_ptr<LicenseProbe>(
    std::optional<iisacc::accounts::native::SocietyTrialEvidence>)>;
[[nodiscard]] std::shared_ptr<LicenseProbe> trialAndPaidLicenseProbe(
    ii::runtime::EventLoop&, std::function<bool(ii::runtime::Task)> worker,
    AccountLicenseProbeFactory paidFactory, int majorVersion,
    iisacc::accounts::native::SessionPersistence persistence,
    std::function<std::int64_t()> clock);
}
