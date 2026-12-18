#if defined(IISACC_FIRST_LAUNCH_ENABLED)
#include "../../FirstLaunchMetrics.h"
#endif
#include "NativeApplicationShellView.h"
#include "NativeApplicationWindow.h"
#include "NativeApplicationRuntime.h"
#include "NativeApplicationLifecycle.h"
#include "NativeApplicationCommand.h"
#include "NativeHelloWorld.h"
#include "NativeSocietyLicense.h"
#include "NativeTrialLicense.h"
#include "NativeTrialStorage.h"
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
#include "NativeExportAgent.h"
#include "NativeExportIpc.h"
#endif
#include <iiAccountManager/NativeAccount.h>
#include <iiGUI/Desktop.h>
#include "NativeAssets.h"
#include "NativeGenerationRuntime.h"
#include "NativeSocietyGeneration.h"
#include "NativeSocietyVideoGeneration.h"
#ifdef DREAMSCAPES_NATIVE_RESIDENT_CLIENT
#include "NativeResidentCommand.h"
#include "NativeSocietyDaemon.h"
#endif
#ifdef DREAMSCAPES_NATIVE_REVIEW_IMAGES
#include "NativeFileImages.h"
#include "NativeCanvasFiles.h"
#endif
#include <iiSocietyHelper>
#include <iiSDKCore>
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincred.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <crt_externs.h>
#if !TARGET_OS_IPHONE
#include <iiUpdateManager/ApplicationLifecycle.h>
#include <mach-o/dyld.h>
#endif
#endif
#if !defined(__APPLE__) && !defined(_WIN32)
extern char **environ;
#endif

namespace {
struct ApplicationResources final {
    std::shared_ptr<dreamscapes::native::NativeApplicationRuntime> runtime;
    std::shared_ptr<dreamscapes::native::NativeApplicationShell> shell;
    dreamscapes::native::NativeApplicationLifecycle lifecycle;
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
    std::shared_ptr<dreamscapes::native::ExportAgentLiveServer> exportAgent;
#endif
    void shutdown() {
        auto result=lifecycle.stop();
        if (result) return;
        if (result.error().cause) {
            try {std::rethrow_exception(result.error().cause);}
            catch (...) {std::throw_with_nested(std::runtime_error(result.error().message));}
        }
        throw std::runtime_error(result.error().message);
    }
    ~ApplicationResources() {try {shutdown();} catch (...) {}}
};
ii::core::Result<void> registerShellShutdown(ApplicationResources &resources,
    const std::shared_ptr<dreamscapes::native::NativeApplicationShell> &shell) {
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
    if (auto result=resources.lifecycle.add("export agent",[&resources] {
            if (resources.exportAgent) resources.exportAgent->close();resources.exportAgent.reset();
        }); !result) return result;
#endif
    const std::weak_ptr<dreamscapes::native::NativeApplicationShell> weak=shell;
    const auto add=[&](std::string name,auto operation) {
        return resources.lifecycle.add(std::move(name),[weak,operation] {
            if (auto owner=weak.lock()) operation(*owner);
        });
    };
    if (auto result=add("license",[](auto &owner) {if (auto license=owner.launchLicense()) license->close();}); !result) return result;
    if (auto result=add("generation",[](auto &owner) {owner.disconnectGenerationQueue();}); !result) return result;
    if (auto result=add("preferences",[](auto &owner) {owner.disconnectGenerationPreferences();}); !result) return result;
    if (auto result=add("society",[](auto &owner) {owner.disconnectSocietyStorage();}); !result) return result;
    if (auto result=add("canvas files",[](auto &owner) {owner.disconnectCanvasFiles();}); !result) return result;
    if (auto result=add("timeline audio",[](auto &owner) {owner.disconnectTimelineAudio();}); !result) return result;
    return add("frame renderer",[](auto &owner) {owner.disconnectFrameRenderer();});
}
std::filesystem::path environmentPath(const char *name) {
    const auto value=std::getenv(name);
    if (!value || !*value) return {};
    auto decoded=ii::core::path_from_utf8(value);
    return decoded?decoded->lexically_normal():std::filesystem::path("invalid-environment-path");
}
iisacc::accounts::native::SessionPersistence trialPersistence() {
#if defined(__linux__)
    auto root=environmentPath("XDG_STATE_HOME");
    if (root.empty()) {auto home=environmentPath("HOME");if (!home.empty()) root=home/".local"/"state";}
    return dreamscapes::native::trialFilePersistence(root/"iisacc"/"dreamscapes",DREAMSCAPES_VERSION_MAJOR);
#else
    using namespace iisacc::accounts::native;
    auto store=std::make_shared<SecureStore>("com.iisacc.license.trial",
        "dreamscapes:"+std::to_string(DREAMSCAPES_VERSION_MAJOR));
    return {.read=[store] {return store->supported()?store->read():SecretResult{SecretResult::Status::error,{}};},
            .write=[store](std::string_view bytes) {return store->supported() && store->write(bytes);}};
#endif
}
std::int64_t licenseWallTime() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
#ifdef DREAMSCAPES_NATIVE_RESIDENT_CLIENT
// The CLI may generate content without opening a window, so it uses the same
// trial and signed paid decision as the GUI before dispatching the request.
bool residentAccessAllowed() {
    using namespace dreamscapes::native;
    ii::runtime::EventLoop loop;
    std::vector<std::jthread> jobs;
    auto worker=[&jobs](ii::runtime::Task task) {
        try {jobs.emplace_back([task=std::move(task)]() mutable {task();});return true;}
        catch (...) {return false;}
    };
    auto factory=[&loop,worker](std::optional<iisacc::accounts::native::SocietyTrialEvidence> evidence) {
        return societyLicenseProbe(loop,worker,applicationVersion,std::move(evidence));
    };
    auto combined=trialAndPaidLicenseProbe(loop,worker,std::move(factory),DREAMSCAPES_VERSION_MAJOR,trialPersistence(),licenseWallTime);
    auto license=LaunchLicense::create(loop,std::move(combined),LicenseFailureMode::viewOnly);
    (void)license->start();
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while (!license->licensed.get() && std::chrono::steady_clock::now()<deadline) {
        (void)loop.poll();std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    (void)loop.poll();const bool allowed=license->licensed.get();
    license->close();jobs.clear();return allowed;
}
#endif
// The previous integrations accepted bearer tokens through the process
// environment. Retire them before starting any worker or child process, while
// leaving device-local credentials untouched until the user removes them.
bool clearLegacyPublicationEnvironment() noexcept {
    try {
#if defined(_WIN32)
        char **entries=_environ;
#elif defined(__APPLE__)
        char **entries=*_NSGetEnviron();
#else
        char **entries=::environ;
#endif
        std::vector<std::string> names;
        for (auto cursor=entries;cursor && *cursor;++cursor) {
            const std::string_view item(*cursor);const auto end=item.find('=');
            const auto name=item.substr(0,end);
            if (end!=item.npos && name.starts_with("DREAMSCAPES_PUBLISH_") && name.ends_with("_ACCESS_TOKEN"))
                names.emplace_back(name);
        }
        for (const auto &name:names) {
#if defined(_WIN32)
            if (_putenv_s(name.c_str(),"")!=0) return false;
#else
            if (unsetenv(name.c_str())!=0) return false;
#endif
        }
        return true;
    } catch (...) {return false;}
}
// iiAccountManager's general Windows store permits roaming credentials.
// Publishing grants instead need device-local persistence; the adapter is
// supplied explicitly to the account manager and never writes plaintext.
bool localPublishingStorageAvailable() {
#if defined(_WIN32)
    return true;
#else
    return iisacc::accounts::native::SecureStore("com.iisacc.dreamscapes","publishing-probe").supported();
#endif
}
bool removeLocalPublishingGrant(std::string_view provider) {
    const auto key="publishing-grant-"+std::string(provider);
#if defined(_WIN32)
    const auto target=key+"@com.iisacc.dreamscapes";
    return CredDeleteA(target.c_str(),CRED_TYPE_GENERIC,0)!=0 || GetLastError()==ERROR_NOT_FOUND;
#else
    iisacc::accounts::native::SecureStore store("com.iisacc.dreamscapes",key);
    return store.supported() && store.remove();
#endif
}
}
int main(int argc,char **argv) {
    using namespace dreamscapes::native;
#if defined(__APPLE__) && !TARGET_OS_IPHONE
    // The actual OS executable path, rather than argv, binds this process to
    // its installation's lifecycle gate until all application work has ended.
    std::uint32_t executableSize = 0;
    (void)_NSGetExecutablePath(nullptr, &executableSize);
    if (!executableSize || executableSize > 1024 * 1024) return 1;
    std::vector<char> executable(executableSize);
    if (_NSGetExecutablePath(executable.data(), &executableSize) != 0) return 1;
    auto protectedRun = iisacc::updates::native::protect_application_run(executable.data(), "dreamscapes");
    if (!protectedRun) { std::cerr << "Dreamscapes update recovery is required. Open Society to continue.\n"; return 1; }
    auto updateLease = std::move(*protectedRun);
#endif
    std::vector<std::string_view> arguments;
    for (int i=1;i<argc;++i) arguments.emplace_back(argv[i]);
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
    // The secret is supplied by the launching user, never a command argument
    // or an MCP field. Starting the local editor endpoint is explicitly opt-in.
    const auto secretValue=std::getenv("DREAMSCAPES_EXPORT_AGENT_TOKEN");
    std::string exportToken=secretValue?secretValue:"";
    if (secretValue) {
#if defined(_WIN32)
        if (_putenv_s("DREAMSCAPES_EXPORT_AGENT_TOKEN","")!=0) {std::cerr<<"Cannot protect the export agent token.\n";return 1;}
#else
        if (unsetenv("DREAMSCAPES_EXPORT_AGENT_TOKEN")!=0) {std::cerr<<"Cannot protect the export agent token.\n";return 1;}
#endif
    }
    if (!arguments.empty() && arguments.front()=="export") {
        if (!clearLegacyPublicationEnvironment()) {std::cerr<<"Cannot clear deprecated publishing credentials.\n";return 1;}
        ExportAgentLicense license=[] {
#ifdef DREAMSCAPES_NATIVE_RESIDENT_CLIENT
            return residentAccessAllowed();
#else
            return false;
#endif
        };
        ExportAgentCurrent current=[exportToken](std::string_view tool,const ii::json::Value &value) {
            return callCurrentExportAgent(tool,value,exportToken);
        };
        return runExportAgentCli(std::span<const std::string_view>(arguments).subspan(1),std::cin,std::cout,std::cerr,license,current);
    }
    std::optional<std::filesystem::path> exportEndpoint;
    std::vector<std::string_view> guiArguments;
    for (std::size_t index=0;index<arguments.size();++index) {
        if (arguments[index]=="--export-agent-listen") {
            if (exportEndpoint || ++index>=arguments.size()) {std::cerr<<"Invalid export agent endpoint.\n";return 2;}
            auto path=ii::core::path_from_utf8(arguments[index]);
            if (!path || !path->is_absolute() || path->lexically_normal()!=*path) {std::cerr<<"Export agent endpoint must be an absolute normalized path.\n";return 2;}
            exportEndpoint=std::move(*path);
        } else guiArguments.push_back(arguments[index]);
    }
    arguments=std::move(guiArguments);
#endif
    // Retain an explicit local cleanup path for credentials from old versions.
    // Removing a stored grant does not revoke it at the provider.
    if (arguments.size()==2 && arguments[0]=="--publishing-forget") {
        const auto provider=arguments[1];
        const bool valid=!provider.empty() && provider.size()<=64 &&
            std::ranges::all_of(provider,[](unsigned char c) {
                return (c>='a' && c<='z') || (c>='0' && c<='9') || c=='-' || c=='_';
            });
        if (!valid) {std::cerr << "Invalid stored grant name.\n";return 2;}
        if (!localPublishingStorageAvailable() || !removeLocalPublishingGrant(provider)) {
            std::cerr << "Could not remove the local grant.\n";return 1;
        }
        std::cout << "Local grant removed. Revoke provider access separately.\n";return 0;
    }
#ifdef DREAMSCAPES_NATIVE_RESIDENT_CLIENT
    if (arguments.size()==1 && arguments[0]=="--iisaccson-stdin") {
        if (!residentAccessAllowed()) {
            std::cerr << "Dreamscapes is in view-only mode. Verify your license or trial.\n";return 1;
        }
        std::string prompt(256*1024+1,'\0');
        std::cin.read(prompt.data(),std::streamsize(prompt.size())); prompt.resize(std::size_t(std::cin.gcount()));
        const auto result=residentCommand(prompt);
        (result.code ? std::cerr : std::cout) << result.text;
        return result.code;
    }
#endif
    std::string initialView;
    bool helloWorld=false;
    if (auto command=applicationCommand(arguments)) {
        helloWorld=command->helloWorld;
        if (!command->initialView && !helloWorld) {
            (command->code ? std::cerr : std::cout) << command->text;
            return command->code;
        }
        if (command->initialView) initialView=std::move(*command->initialView);
    }
    // Do not inherit deprecated publishing tokens into worker processes. Only
    // The removed integrations must not leak old grants into child processes.
    if (!clearLegacyPublicationEnvironment()) {
        std::cerr << "Dreamscapes: cannot clear deprecated publishing credentials\n"; return 1;
    }
    std::vector<std::string> coreArguments;
    for (int i=0;i<argc;++i) coreArguments.emplace_back(argv[i]);
    ii::runtime::Application application(std::move(coreArguments),{.workers={.workers=4,.capacity=64}});
    if (helloWorld) {
        auto result=runHelloWorld(application);
        if (!result) {std::cerr << "Dreamscapes: " << describeApplicationError(result.error()) << '\n'; return 1;}
        return *result;
    }
#if defined(IISACC_FIRST_LAUNCH_ENABLED)
    // Each GUI process makes at most one silent attempt. The scheduler owns its
    // data and does not retain the UI, application runtime or account state.
    try {
        const auto preferences=dreamscapes::preferences::generationPreferencesPath();
        if (!preferences.empty()) first_launch_metrics::schedule_native({
            .enabled=true, .direct_distribution=true,
            .marker=preferences.parent_path()/"first_launch_reported", .product="dreamscapes",
            .app_version=IISACC_FIRST_LAUNCH_VERSION, .endpoint=IISACC_FIRST_LAUNCH_ENDPOINT});
    } catch (...) {}
#endif
    auto resources=std::make_shared<ApplicationResources>();
    const std::weak_ptr<ApplicationResources> weakResources=resources;
    resources->runtime=NativeApplicationRuntime::create(application,[weakResources] {
        if (auto owner=weakResources.lock()) owner->shutdown();
    });
    if (auto attached=resources->runtime->attach(); !attached) {
        std::cerr << "Dreamscapes: " << describeApplicationError(attached.error()) << '\n'; return 1;
    }
    ii::gui::HostOptions options;
    options.title="Dreamscapes";
    // Preserve the former desktop window geometry while the views are moved.
    options.size={1920,1200};
    options.minimum_size={320,480};
    // Cocoa can place native traffic lights over a full-size content surface.
    // Other hosts retain their system frame and use the same LVUI content bar.
    const bool nativeTitleControls=ii::gui::supports_custom_window_chrome() &&
        ii::gui::host_capabilities().backend==ii::gui::HostBackend::cocoa;
    if (nativeTitleControls) options.chrome=ii::gui::WindowChrome::custom;
    auto windowLink=std::make_shared<std::weak_ptr<NativeApplicationWindow>>();
    auto window=NativeApplicationWindow::create(std::move(options),[initialView=std::move(initialView),windowLink,resources,nativeTitleControls
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
            ,exportEndpoint=std::move(exportEndpoint),exportToken=std::move(exportToken)
#endif
            ](ii::runtime::EventLoop &loop) mutable
            -> ii::core::Result<NativeApplicationWindow::Content> {
        if (&loop!=&resources->runtime->eventLoop())
            return ii::core::fail(ii::core::ErrorCode::failed,"Native window did not use the Core application event loop");
        auto shell=NativeApplicationShell::create(queueReadySvg);
        shell->preferencesWorkspace()->setAccountActions(societyAccountUrl,licensePricingUrl,
            [](std::string_view url) {return ii::gui::open_external_url(url);});
        if (nativeTitleControls) shell->titleBar()->setWindowFeatures(true,[windowLink]() -> ii::core::Result<void> {
            if (auto window=windowLink->lock()) return window->beginWindowDrag();
            return ii::core::fail(ii::core::ErrorCode::closed,"Native window is closed");
        });
        resources->shell=shell;
        if (auto registered=registerShellShutdown(*resources,shell); !registered)
            return std::unexpected(registered.error());
#ifdef DREAMSCAPES_NATIVE_REVIEW_IMAGES
        shell->setReviewImageResolver(std::make_shared<NativeFileImages>(loop,resources->runtime->workers(),previewCanvasFile));
#endif
        if (auto connected=shell->connectFrameRenderer(loop,std::make_shared<dreamscapes::editor::RuntimeFrameExecutor>(resources->runtime->workers())); !connected)
            return std::unexpected(connected.error());
        const std::weak_ptr<ApplicationResources> weakResources=resources;
        if (auto connected=shell->connectTimelineAudio(loop,[weakResources](ii::runtime::Task task) {
                if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::audio,std::move(task));
                return false;
            }); !connected) return std::unexpected(connected.error());
        auto license=LaunchLicense::createForApplication(loop,[&] {
            auto worker=[weakResources](ii::runtime::Task task) {
                if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::general,std::move(task));
                return false;
            };
            auto factory=[&loop,worker](std::optional<iisacc::accounts::native::SocietyTrialEvidence> evidence) {
                return societyLicenseProbe(loop,worker,applicationVersion,std::move(evidence));
            };
            return trialAndPaidLicenseProbe(loop,std::move(worker),std::move(factory),DREAMSCAPES_VERSION_MAJOR,trialPersistence(),licenseWallTime);
        });
        if (license) {
            shell->setLaunchLicense(license);
            (void)license->start();
        }
        const auto preferencesPath=dreamscapes::preferences::generationPreferencesPath();
        if (!preferencesPath.empty()) {
            if (auto connected=shell->connectGenerationPreferences(loop,[weakResources](ii::runtime::Task task) {
                    if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::preferences,std::move(task));
                    return false;
                },preferencesPath); !connected) return std::unexpected(connected.error());
        }
        if (auto connected=shell->connectCanvasFiles(loop,[weakResources](ii::runtime::Task task) {
                if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::general,std::move(task));
                return false;
            }); !connected) return std::unexpected(connected.error());
#ifdef DREAMSCAPES_NATIVE_EXPORT_AGENT
        if (exportEndpoint) {
            const std::weak_ptr<NativeApplicationShell> weakShell=shell;
            auto agent=ExportAgentLiveServer::listen(loop,shell->documentSession(),[weakResources](ii::runtime::Task task) {
                    if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::general,std::move(task));
                    return false;
                },[weakShell] {if (auto owner=weakShell.lock()) return owner->editorActive();return false;},
                std::move(*exportEndpoint),std::move(exportToken));
            if (!agent) return std::unexpected(agent.error());
            resources->exportAgent=std::move(*agent);
        }
#endif
        const auto explicitSocietyRoot=environmentPath("SOCIETY_CONTAINER_PATH");
        SocietyStorageAccess societyStorage;
#ifdef DREAMSCAPES_NATIVE_RESIDENT_CLIENT
        // Desktop data comes from the running daemon. SOCIETY_CONTAINER_PATH
        // is only a constraint on its selected drive, never a fallback.
        societyStorage=societyDaemonStorage({},explicitSocietyRoot);
#else
        const auto societySelection=iiSocietyHelper::Monitoring::defaultSelectionFile();
        if (!societySelection.empty()) societyStorage=localSocietyStorage(societySelection,explicitSocietyRoot);
#endif
        if (societyStorage.read) {
            if (auto connected=shell->connectSocietyStorage(loop,[weakResources](ii::runtime::Task task) {
                    if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::general,std::move(task));
                    return false;
                },societyStorage); !connected) return std::unexpected(connected.error());
            GenerationWorkerPaths paths;
            paths.explicitExecutable=environmentPath("IILD_GENERATOR_EXECUTABLE");
            paths.python=environmentPath("IILD_PYTHON_EXECUTABLE");
            paths.requireAutoQ8=true;
#ifdef DREAMSCAPES_DIFFUSION_EXECUTABLE
            const auto configuredWorker=ii::core::path_from_utf8(DREAMSCAPES_DIFFUSION_EXECUTABLE);
            paths.configuredExecutable=configuredWorker?configuredWorker->lexically_normal():
                std::filesystem::path("invalid-configured-worker-path");
#endif
#ifdef DREAMSCAPES_DIFFUSION_PACKAGE_WORKER
            paths.requireConfiguredExecutable=false;
            paths.requireLongVideo=true;
#endif
            auto home=environmentPath("HOME");
#if defined(_WIN32)
            paths.windows=true;
            if (home.empty()) home=environmentPath("USERPROFILE");
#endif
            if (!home.empty()) paths.sdkRoot=home/".local"/"SDK"/"iiLocalDiffusion";
            const auto discovery=discoverGenerationRuntime(loop,[weakResources](ii::runtime::Task task) {
                    if (auto owner=weakResources.lock()) return owner->runtime->post(RuntimeLane::general,std::move(task));
                    return false;
                },std::move(paths),{},[weakResources,loopPointer=&loop,read=std::move(societyStorage.read),explicitSocietyRoot](auto result) mutable {
                    auto owner=weakResources.lock();
                    if (!owner || !owner->shell) return;
                    auto &shell=owner->shell;
                    if (!result) {shell->reportGenerationError(false,result.error().message);return;}
                    SocietyGenerationOptions generationOptions{{},explicitSocietyRoot,std::move(result->stagingRoot),std::move(read)};
                    auto transport=dreamscapes::generation::processWorkerTransport(std::move(result->command));
                    auto imageRunner=dreamscapes::generation::makeWorkerGenerationRunner(societyGenerationServices(generationOptions,transport));
                    auto videoRunner=makeSocietyVideoRunner(std::move(generationOptions),std::move(transport));
                    dreamscapes::generation::QueueRunner runner=[imageRunner=std::move(imageRunner),videoRunner=std::move(videoRunner)](
                        const auto &request,const auto &canceled,const auto &progress,const auto &output) {
                        if (request.media=="Image") return imageRunner(request,canceled,progress,output);
                        if (request.media=="Video") return videoRunner(request,canceled,progress,output);
                        return dreamscapes::generation::QueueCompletion{dreamscapes::generation::QueueState::Failed,"Unsupported generation media"};
                    };
                    auto connected=shell->connectGenerationQueue(*loopPointer,[weakResources](ii::runtime::Task task) {
                        if (auto active=weakResources.lock()) return active->runtime->post(RuntimeLane::generation,std::move(task));
                        return false;
                    },std::move(runner),true,true);
                    if (!connected) shell->reportGenerationError(false,connected.error().message);
                });
            if (!discovery) shell->reportGenerationError(false,discovery.error().message);
        }
        shell->setCanvasFilePicker([windowLink](ii::gui::FileDialogOptions options,ii::gui::FileDialogCompletion completion) {
            if (auto window=windowLink->lock()) return window->chooseFile(std::move(options),std::move(completion));
            return ii::core::Result<void>{ii::core::fail(ii::core::ErrorCode::closed,"Native window is closed")};
        });
        if (!initialView.empty())
            if (auto changed=shell->navigate(initialView); !changed) return std::unexpected(changed.error());
        return NativeApplicationWindow::Content{
            .build=[shell](ii::gui::WidgetBuilder &builder){return buildNativeDreamscapesShell(builder,{},shell);},
            .resources=resources,
            .resize=[shell](ii::gui::Size size){return shell->setViewport(size);}};
    });
    *windowLink=window;
    if (auto attached=window->attach(application); !attached) {
        std::cerr << "Dreamscapes: " << describeApplicationError(attached.error()) << '\n'; return 1;
    }
    auto result=application.exec();
    if (!result) {std::cerr << "Dreamscapes: " << describeApplicationError(result.error()) << '\n'; return 1;}
    return *result;
}
