#pragma once
#include <iiAccountManager/BrowserSession.h>
#include <filesystem>

namespace dreamscapes::native {
// Linux has no default iiAccountManager secure store. The caller supplies a
// per-user state directory; empty or unsafe paths fail closed. Other platforms
// use TrialManager's OS credential store by passing an empty adapter.
[[nodiscard]] iisacc::accounts::native::SessionPersistence trialFilePersistence(
    std::filesystem::path stateDirectory, int majorVersion);
}
