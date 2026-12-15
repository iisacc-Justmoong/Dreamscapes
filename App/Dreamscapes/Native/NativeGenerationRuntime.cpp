#include "NativeGenerationRuntime.h"
#include <iiFileProvider>
#include <iiJson>
#include <iiSDKCore>
#include <algorithm>
#include <cctype>
#include <cstdint>

namespace dreamscapes::native {
namespace {
// The capability file is installed beside the launcher, independently of
// the package's data-directory layout.
// This bounded, read-only check never starts a worker or executes model code.
bool supportsCapability(const std::filesystem::path &worker,std::string_view key,std::string_view expected) {
    try {
        const auto marker=worker.parent_path()/"iild-generate.capabilities.json";
        const auto bytes=iiFileProvider::native::File::read(marker,4096);
        const auto parsed=ii::json::parse(bytes,{.input_bytes=4096,.string_bytes=1024});
        if (!parsed) return false;
        const auto object=parsed->get<ii::json::Value::Object>();
        if (!object) return false;
        const auto schema=object->get().find("schema");
        if (schema==object->get().end()) return false;
        const auto signedVersion=schema->second.get<std::int64_t>();
        const auto unsignedVersion=schema->second.get<std::uint64_t>();
        if ((!signedVersion || signedVersion->get()!=1) && (!unsignedVersion || unsignedVersion->get()!=1)) return false;
        const auto found=object->get().find(std::string(key));
        if (found==object->get().end()) return false;
        const auto value=found->second.get<std::string>();
        return value && value->get()==expected;
    } catch (...) {return false;}
}
}
ii::core::Result<std::vector<std::string>> findGenerationWorker(const GenerationWorkerPaths &paths) {
    using ii::core::ErrorCode;
    namespace fs=std::filesystem;
    try {
    const auto available=[&](const fs::path &path,bool executable) {
        if (!path.is_absolute() || path!=path.lexically_normal()) return false;
        std::error_code error;const auto status=fs::status(path,error);
        if (error || !fs::is_regular_file(status)) return false;
        constexpr auto bits=fs::perms::owner_exec|fs::perms::group_exec|fs::perms::others_exec;
        return !executable || paths.windows || (status.permissions()&bits)!=fs::perms::none;
    };
    auto worker=paths.explicitExecutable;
    if (worker.empty() && (paths.requireConfiguredExecutable || available(paths.configuredExecutable,true)))
        worker=paths.configuredExecutable;
    if (worker.empty()) {
        if (!paths.sdkRoot.is_absolute() || paths.sdkRoot!=paths.sdkRoot.lexically_normal())
            return ii::core::fail(ErrorCode::invalid_argument,"The iiLocalDiffusion SDK location is unavailable");
        if (paths.windows && available(paths.sdkRoot/"bin"/"iild-generate.exe",true))
            worker=paths.sdkRoot/"bin"/"iild-generate.exe";
        else worker=paths.sdkRoot/"bin"/"iild-generate";
    }
    if (!available(worker,true)) return ii::core::fail(ErrorCode::failed,"The configured iiLocalDiffusion worker is unavailable or not executable");
    if (paths.requireLongVideo && paths.explicitExecutable.empty() &&
        !supportsCapability(worker,"video_duration","unbounded-request-v1"))
        return ii::core::fail(ErrorCode::unsupported,"The iiLocalDiffusion worker does not declare long-video support; update the SDK worker");
    if (paths.requireAutoQ8 && paths.explicitExecutable.empty() &&
        !supportsCapability(worker,"auto_q8","native-krea2-budget-v1"))
        return ii::core::fail(ErrorCode::unsupported,"The iiLocalDiffusion worker does not support automatic Q8; update the SDK worker");
    auto encoded=ii::core::path_to_utf8(worker);
    if (!encoded) return ii::core::fail(ErrorCode::invalid_argument,"The worker path is not valid UTF-8");
    auto extension=worker.extension().string();
    std::ranges::transform(extension,extension.begin(),[](unsigned char c){return char(std::tolower(c));});
    if (!paths.windows || extension==".exe") return std::vector<std::string>{std::move(*encoded)};
    if (!available(paths.python,true))
        return ii::core::fail(ErrorCode::failed,"The Windows worker requires an absolute IILD_PYTHON_EXECUTABLE");
    auto python=ii::core::path_to_utf8(paths.python);
    if (!python) return ii::core::fail(ErrorCode::invalid_argument,"The worker interpreter path is not valid UTF-8");
    return std::vector<std::string>{std::move(*python),std::move(*encoded)};
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot inspect the iiLocalDiffusion worker",std::current_exception());
    }
}
ii::core::Result<void> discoverGenerationRuntime(ii::runtime::EventLoop &loop,
    std::function<bool(ii::runtime::Task)> submit,GenerationWorkerPaths paths,std::filesystem::path stagingRoot,
    std::function<void(ii::core::Result<GenerationRuntimeDiscovery>)> completion) {
    using ii::core::ErrorCode;
    if (!submit || !completion) return ii::core::fail(ErrorCode::invalid_argument,"Generation discovery requires an executor and completion");
    const auto sender=loop.sender();
    try {
        if (!submit([sender,paths=std::move(paths),stagingRoot=std::move(stagingRoot),completion=std::move(completion)]() mutable {
            auto discover=[&]() -> ii::core::Result<GenerationRuntimeDiscovery> {
                try {
                    auto command=findGenerationWorker(paths);
                    if (!command) return std::unexpected(command.error());
                    std::error_code error;
                    if (stagingRoot.empty()) stagingRoot=std::filesystem::temp_directory_path(error);
                    if (error || !stagingRoot.is_absolute())
                        return ii::core::fail(ErrorCode::failed,"The generation staging location is unavailable");
                    auto canonical=std::filesystem::canonical(stagingRoot,error);
                    if (error || !std::filesystem::is_directory(canonical,error) || error)
                        return ii::core::fail(ErrorCode::failed,"The generation staging location is unavailable");
                    return GenerationRuntimeDiscovery{std::move(*command),std::move(canonical)};
                } catch (...) {
                    return ii::core::fail(ErrorCode::failed,"Cannot discover the generation runtime",std::current_exception());
                }
            };
            auto result=discover();
            (void)sender.post([completion=std::move(completion),result=std::move(result)]() mutable {
                completion(std::move(result));
            });
        })) return ii::core::fail(ErrorCode::busy,"Cannot schedule generation runtime discovery");
        return {};
    } catch (...) {
        return ii::core::fail(ErrorCode::failed,"Cannot schedule generation runtime discovery",std::current_exception());
    }
}
}
