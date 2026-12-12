#include "NativeApplicationShellView.h"
#include "NativeApplicationShell.generated.h"
#include "NativeErrorNotification.generated.h"
#include "NativeLicenseGateView.h"
#include "NativeTitleBarView.h"
#include "NativeRemakeStart.h"
#include "NativeRemakeNavigator.h"
#include "NativeRemakeDocument.h"
#include "NativeRemakePreset.h"
#include "NativeRemakeExport.h"
#include "NativeRemakeGeneration.h"
#include "NativeRemakeVideoReview.h"
#include "NativeRemakeProperties.h"
#include "NativeRemakeExportProfiles.h"
#include "NativeRemakeArtboardDraft.h"
#include "NativeAssets.h"
#include "Dreamscapes/Views/Home/NativeHomeWorkspaceView.h"
#include "Dreamscapes/Views/Home/NativeHomeLandingView.h"
#include "Dreamscapes/Views/Editor/NativeEditorWorkspaceView.h"
#include "Dreamscapes/Views/Result/NativeGenerationReviewWorkspace.h"

namespace dreamscapes::native {
namespace {
// Retains the document data and its presentation subscription while the
// document shell is mounted. The callback only copies immutable row values.
struct RemakeDocumentLifetime final {
    std::shared_ptr<DocumentSession> document;
    std::shared_ptr<RemakeNavigatorModel> navigator;
    std::weak_ptr<RemakeDocumentModel> view;
    ii::core::ObservableSubscription rows,exportAvailability;
};
// A shell may outlive its host. Retired hosts must not receive navigation or
// license updates, and retiring an old host must not affect a replacement.
struct ApplicationViewLifetime final {bool active=true;};

ii::core::Result<void> buildDocumentShell(ii::gui::WidgetBuilder &builder,
                                         const std::shared_ptr<NativeApplicationShell> &shell,bool precisionEditor=false) {
    auto lifetime=std::make_shared<RemakeDocumentLifetime>();
    lifetime->document=shell->documentSession();
    const std::weak_ptr<DocumentSession> document=lifetime->document;
    const std::weak_ptr<RemakeDocumentLifetime> weakLifetime=lifetime;
    lifetime->navigator=std::make_shared<RemakeNavigatorModel>([document](std::string token) -> ii::core::Result<void> {
        if (auto owner=document.lock()) return owner->selectArtboard(token);
        return ii::core::fail(ii::core::ErrorCode::closed,"Document session is closed");
    },[weakLifetime]() -> ii::core::Result<void> {
        auto owner=weakLifetime.lock();
        auto view=owner?owner->view.lock():nullptr;
        if (!owner || !view || !owner->document->hasDocument.get())
            return ii::core::fail(ii::core::ErrorCode::closed,"Document session is closed");
        try {
            const auto generation=owner->document->documentGeneration.get();
            auto workspace=canvas::WorkspaceModel::create(canvasCatalog);
            workspace->setCreateHandler([weakLifetime,generation](vm::Value specification) -> ii::core::Result<void> {
                auto current=weakLifetime.lock();
                if (!current || current->document->documentGeneration.get()!=generation)
                    return ii::core::fail(ii::core::ErrorCode::cancelled,"The active document changed while choosing a preset");
                auto spec=parseRemakeArtboardSpec(specification);
                if (!spec) return std::unexpected(spec.error());
                auto snapshot=current->document->snapshot();
                if (!snapshot) return ii::core::fail(ii::core::ErrorCode::closed,"Document session is closed");
                auto board=makeRemakeArtboard(*snapshot,spec->name,spec->width,spec->height,spec->background);
                if (!board) return std::unexpected(board.error());
                if (auto inserted=current->document->insertArtboard(std::move(*board)); !inserted) return inserted;
                if (auto active=current->view.lock()) active->showInspectorView({});
                return {};
            });
            const std::weak_ptr<RemakeDocumentModel> weakView=view;
            auto preset=RemakePresetModel::create(std::move(workspace),[weakView] {
                if (auto active=weakView.lock()) active->showInspectorView({});
            });
            auto source=ii::gui::compiled_view_source([preset](ii::gui::WidgetBuilder &widgets) {
                return buildRemakePreset(widgets,{},preset);
            });
            view->showInspectorView(std::move(source));
            return {};
        } catch (...) {
            return ii::core::fail(ii::core::ErrorCode::failed,"Cannot open artboard presets",std::current_exception());
        }
    },[document](std::string id,std::string name) -> ii::core::Result<void> {
        if (auto owner=document.lock()) return owner->renameArtboard(id,std::move(name));
        return ii::core::fail(ii::core::ErrorCode::closed,"Document session is closed");
    },[document](std::string id,std::size_t destination) -> ii::core::Result<void> {
        if (auto owner=document.lock()) return owner->moveArtboard(id,destination);
        return ii::core::fail(ii::core::ErrorCode::closed,"Document session is closed");
    },[weakLifetime]() -> ii::core::Result<void> {
        auto lifetime=weakLifetime.lock();auto view=lifetime?lifetime->view.lock():nullptr;
        if (!lifetime || !view) return ii::core::fail(ii::core::ErrorCode::closed,"Document view is closed");
        const std::weak_ptr<RemakeDocumentModel> weakView=view;
        auto panel=RemakePropertiesModel::create(lifetime->document,[weakView] {
            if(auto active=weakView.lock())active->showInspectorView({});
        });
        auto source=ii::gui::compiled_view_source([panel](ii::gui::WidgetBuilder &widgets) {
            return buildRemakeProperties(widgets,{},panel);
        });
        view->showInspectorView(std::move(source));return {};
    });
    const std::weak_ptr<RemakeNavigatorModel> navigator=lifetime->navigator;
    lifetime->rows=lifetime->document->artboards.observe([navigator](const auto &rows,std::uint64_t) {
        if (auto owner=navigator.lock()) owner->update(rows);
    },true);
    auto navigationView=ii::gui::compiled_view_source([navigator=lifetime->navigator](ii::gui::WidgetBuilder &widgets) {
        return buildRemakeNavigator(widgets,{},navigator);
    });
    auto compactNavigationView=ii::gui::compiled_view_source([navigator=lifetime->navigator](ii::gui::WidgetBuilder &widgets) {
        return buildRemakeCompactNavigator(widgets,{},navigator);
    });
    const std::weak_ptr<NativeApplicationShell> weak=shell;
    auto contentView=ii::gui::compiled_view_source([weak](ii::gui::WidgetBuilder &widgets) -> ii::core::Result<void> {
        auto owner=weak.lock();
        if (!owner) return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes window is closed");
        // Navigation already remounts the document shell. Building the active
        // page here removes a redundant content activation and keeps the
        // editor within iiGUI's bounded embedding depth.
        const auto page=owner->page.get();
        if (!page) return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes page is unavailable");
        return page->build(widgets);
    });
    auto handler=[weak,weakLifetime](RemakeDocumentAction action) -> ii::core::Result<void> {
        auto owner=weak.lock();
        if (!owner) return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes window is closed");
        if (action==RemakeDocumentAction::home) return owner->navigate("home");
        if (action==RemakeDocumentAction::openDocument) return owner->requestCanvasOpen();
        if (action==RemakeDocumentAction::saveDocument) return owner->requestCanvasSave();
        auto lifetime=weakLifetime.lock();auto view=lifetime?lifetime->view.lock():nullptr;
        if (!lifetime || !view) return ii::core::fail(ii::core::ErrorCode::closed,"Document view is closed");
        if (action==RemakeDocumentAction::generateImage || action==RemakeDocumentAction::generateVideo) {
            const bool video=action==RemakeDocumentAction::generateVideo;
            auto selected=owner->composer()->dispatch(home::HomeComposerCommandKind::chooseMedia,video?"Video":"Image");
            if (!selected) return selected;
            const std::weak_ptr<RemakeDocumentModel> weakView=view;
            auto panel=RemakeGenerationModel::createWithJob(lifetime->document,owner->generation(video),
                [weak,video](vm::Value values) -> ii::core::Result<generation::Queue::Job> {
                    if (auto shell=weak.lock()) return shell->submitArtboardGeneration(video,std::move(values));
                    return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes window is closed");
                },[weak,weakView,video](generation::Queue::Job job) {
                    auto shell=weak.lock();auto active=weakView.lock();
                    if(!shell || !active)return;
                    if(!video){if(auto shown=shell->navigate("review");!shown)shell->reportGenerationError(false,shown.error().message);return;}
                    if(!shell->generationQueue() || !shell->canvasFiles()) {
                        shell->reportGenerationError(true,"Video review services are unavailable");return;
                    }
                    try {
                        auto review=RemakeVideoReviewModel::create(shell->documentSession(),shell->generationQueue(),
                            std::move(job),shell->canvasFiles(),[weak](const vm::Value &entry) -> ii::core::Result<void> {
                                if(auto owner=weak.lock())return owner->applyGenerationResult(entry);
                                return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes window is closed");
                            },[weakView]{if(auto owner=weakView.lock())owner->showInspectorView({});},videoImportAvailable(),shell->createReviewPlayback());
                        auto source=ii::gui::compiled_view_source([review](ii::gui::WidgetBuilder &widgets) {
                            return buildRemakeVideoReview(widgets,{},review);
                        });
                        active->showInspectorView(std::move(source));
                    } catch (...) {shell->reportGenerationError(true,"Cannot open video review");}
                },
                [weakView] {if(auto active=weakView.lock())active->showInspectorView({});});
            auto source=ii::gui::compiled_view_source([panel](ii::gui::WidgetBuilder &widgets) {
                return buildRemakeGeneration(widgets,{},panel);
            });
            view->showInspectorView(std::move(source));return {};
        }
        auto exporter=owner->artboardExport();
        if (!exporter || !exporter->available.get())
            return ii::core::fail(ii::core::ErrorCode::unsupported,"Artboard export is unavailable");
        const std::weak_ptr<RemakeDocumentModel> weakView=view;
        auto profiles=parseRemakeExportProfiles(remakeExportProfilesJson);
        if (!profiles) return ii::core::fail(ii::core::ErrorCode::failed,profiles.error().message);
        auto panel=RemakeExportModel::create(lifetime->document,std::move(exporter),[weakView] {
            if (auto active=weakView.lock()) active->showInspectorView({});
        },std::move(*profiles),videoExportAvailable());
        auto source=ii::gui::compiled_view_source([panel](ii::gui::WidgetBuilder &widgets) {
            return buildRemakeExport(widgets,{},panel);
        });
        view->showInspectorView(std::move(source));
        return {};
    };
    auto model=std::make_shared<RemakeDocumentModel>(lifetime->document->title,lifetime->document->dirty,
        std::move(navigationView),std::move(compactNavigationView),std::move(contentView),std::move(handler),lifetime);
    lifetime->view=model;
    if (auto exporter=shell->artboardExport()) {
        const std::weak_ptr<RemakeDocumentModel> weakView=model;
        lifetime->exportAvailability=exporter->available.observe([weakView](bool value,std::uint64_t) {
            if (auto view=weakView.lock()) (void)view->canExport.set(value);
        },true);
    }
    if (precisionEditor) {
        // Keep the existing document, generation and export controllers alive,
        // but present their inspector inside the precision editor itself.
        auto workspace=shell->editorWorkspace();
        auto actions=std::make_shared<editor::WorkspaceModel::HostActions>();
        actions->home=[model]{return model->dispatch(RemakeDocumentAction::home);};
        actions->artboards=[model]() -> ii::core::Result<void> {model->showInspectorView(model->navigator);return {};};
        actions->exportArtboards=[model]{return model->dispatch(RemakeDocumentAction::exportArtboards);};
        actions->generateImage=[model]{return model->dispatch(RemakeDocumentAction::generateImage);};
        actions->generateVideo=[model]{return model->dispatch(RemakeDocumentAction::generateVideo);};
        workspace->setHostActions(actions);
        const std::weak_ptr<editor::WorkspaceModel> weakWorkspace=workspace;
        const std::weak_ptr<RemakeDocumentModel> weakView=model;
        actions->inspector=model->inspector.observe([weakWorkspace](const auto &view,std::uint64_t) {
            if (auto owner=weakWorkspace.lock()) owner->setExternalPanel(view);
        },true);
        actions->selection=workspace->activePanel.observe([weakView](const std::string &panel,std::uint64_t) {
            if (panel!="external") if (auto view=weakView.lock();view && view->inspector.get()) view->showInspectorView({});
        });
        actions->exportAvailability=model->canExport.observe([weakWorkspace](bool available,std::uint64_t) {
            if (auto owner=weakWorkspace.lock()) (void)owner->hostCanExport.set(available);
        },true);
        workspace->showElementsPanel();
        if (auto retire=builder.on_retire([weakWorkspace,weakActions=std::weak_ptr(actions)] {
            if (auto owner=weakWorkspace.lock()) if (auto expected=weakActions.lock()) owner->clearHostActions(expected);
        });!retire) {workspace->clearHostActions(actions);return retire;}
        if (auto built=editor::buildWorkspace(builder,{},workspace);!built) {workspace->clearHostActions(actions);return built;}
        return {};
    }
    return buildRemakeDocument(builder,{},std::move(model));
}

ii::core::Result<void> buildApplicationShell(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
        std::shared_ptr<NativeApplicationShell> model,bool remake,bool landing) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Native shell requires a model");
    auto root=builder.zstack(parent,"applicationRoot",{.alignment=ii::gui::StackAlignment::stretch});
    if (!root) return std::unexpected(root.error());
    if (auto flex=root->set_flex(1); !flex) return flex;
    // Native panels can leave no focused child after a pointer gesture. The
    // root remains the keyboard target in that case; the route predicate
    // prevents document history from firing on other application pages.
    auto history=editor::historyShortcuts(model->editorWorkspace());
    if (auto input=root->set_input_handler([weak=std::weak_ptr(model),history=std::move(history)](const ii::gui::WidgetInput &event) mutable -> ii::core::Result<bool> {
        const auto shell=weak.lock();
        return shell && shell->editorActive()?history(event):ii::core::Result<bool>{false};
    });!input) return input;
    auto layout=builder.vstack(*root,"applicationLayout",{.spacing=0,.alignment=ii::gui::StackAlignment::stretch});
    if (!layout) return std::unexpected(layout.error());
    if (auto title=buildNativeTitleBar(builder,*layout,model->titleBar()); !title) return title;
    auto host=builder.content_host(*layout,"applicationContent");
    if (!host) return std::unexpected(host.error());
    if (auto flex=host->set_flex(1); !flex) return flex;
    auto gateHost=builder.content_host(*root,"applicationLicenseGate");
    if (!gateHost) return std::unexpected(gateHost.error());
    auto notificationHost=builder.content_host(*root,"applicationErrorNotifications");
    if (!notificationHost) return std::unexpected(notificationHost.error());
    // Only the popup's controls consume input; an empty overlay must not
    // intercept the title bar or the workspace beneath it.
    if (auto passthrough=notificationHost->set_content_input_passthrough(true); !passthrough) return passthrough;
    if (auto collapsed=notificationHost->set_collapse_when_empty(true); !collapsed) return collapsed;
    auto notification=model->notifications();
    auto notificationMounted=notificationHost->set_content([host=*notificationHost,notification](ii::gui::WidgetBuilder &content) {
        auto factories=lvui::native::BackendFactories{}.with<NativeErrorNotificationBackend>([notification] {
            return NativeErrorNotificationBackend(notification);
        });
        if (auto built=lvui_generated::NativeErrorNotification::build(content,{},[](auto &) {},nullptr,factories); !built) return built;
        return content.on_publish([host,weak=std::weak_ptr(notification)] {
            if (auto value=weak.lock()) if (auto popup=host.content_item("errorNotification")) value->attach(*popup);
        });
    });
    if (!notificationMounted) return notificationMounted;
    model->setRoot(*root);
    const std::weak_ptr<NativeApplicationShell> weak=model;
    auto remakeStart=std::make_shared<RemakeStartModel>([weak](RemakeStartAction action) -> ii::core::Result<void> {
        const auto owner=weak.lock();
        if (!owner) return ii::core::fail(ii::core::ErrorCode::closed,"Dreamscapes window is closed");
        if (action==RemakeStartAction::openDocument) return owner->requestCanvasOpen();
        return owner->navigate("canvas");
    });
    auto lifetime=std::make_shared<ApplicationViewLifetime>();
    const std::weak_ptr<ApplicationViewLifetime> weakLifetime=lifetime;
    if (auto retained=builder.retain(lifetime);!retained) return retained;
    if (auto retired=builder.on_retire([weakLifetime] {if (auto state=weakLifetime.lock()) state->active=false;});!retired) return retired;
    auto mount=[host=*host,weak,weakLifetime,remake,remakeStart,landing]() -> ii::core::Result<void> {
        const auto state=weakLifetime.lock();
        if (!state || !state->active) return {};
        auto value=weak.lock();
        if (!value) return ii::core::fail(ii::core::ErrorCode::closed,"Native shell has closed");
        return host.set_content([value,remake,remakeStart,landing](ii::gui::WidgetBuilder &content) {
            if (value->atHome.get()) {
                if (landing) return home::buildHomeLanding(content,{},value->workspace(),value->homeLanding(),value->homeImages());
                if (remake && !value->documentSession()->hasDocument.get())
                    return buildRemakeStart(content,{},remakeStart,remakeEmptyCanvasSvg);
                return home::buildHomeWorkspace(content,{},value->workspace());
            }
            if (auto review=value->reviewWorkspace())
                return dreamscapes::review::buildGenerationReviewWorkspace(content,{},std::move(review),value->homeImages());
            if (remake && value->documentSession()->hasDocument.get())
                return buildDocumentShell(content,value,landing && value->editorRoute());
            auto factories=lvui::native::BackendFactories{}.with<NativeApplicationShellBackend>([value] {return NativeApplicationShellBackend(value);});
            return lvui_generated::NativeApplicationShell::build(content,{},[](auto &) {},nullptr,factories);
        });
    };
    // Give the popup its own lifetime so a license decision cannot replace the workspace generation.
    auto mountGate=[host=*gateHost,weak,weakLifetime]() -> ii::core::Result<void> {
        const auto state=weakLifetime.lock();
        if (!state || !state->active) return {};
        auto value=weak.lock();
        if (!value) return ii::core::fail(ii::core::ErrorCode::closed,"Native shell has closed");
        const auto license=value->launchLicense();
        if (!license || !license->gateVisible.get()) {
            if (auto cleared=host.clear_content(); !cleared) return cleared;
            value->setLicenseGateBridge({});
            return {};
        }
        std::shared_ptr<NativeLicenseBridge> bridge;
        auto mounted=host.set_content([&](ii::gui::WidgetBuilder &content) -> ii::core::Result<void> {
            auto gate=buildLicenseGate(content,{},license);
            if (!gate) return std::unexpected(gate.error());
            bridge=std::move(*gate);
            return {};
        });
        if (mounted) value->setLicenseGateBridge(std::move(bridge));
        return mounted;
    };
    model->setViewChangeHandler(mount);
    model->setLicenseGateChangeHandler(mountGate);
    if (auto mounted=mount(); !mounted) return mounted;
    return mountGate();
}
} // namespace
ii::core::Result<void> buildNativeApplicationShell(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
        std::shared_ptr<NativeApplicationShell> model) {
    return buildApplicationShell(builder,parent,std::move(model),false,false);
}
ii::core::Result<void> buildNativeRemakeApplicationShell(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
        std::shared_ptr<NativeApplicationShell> model) {
    return buildApplicationShell(builder,parent,std::move(model),true,false);
}
ii::core::Result<void> buildNativeDreamscapesShell(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
        std::shared_ptr<NativeApplicationShell> model) {
    return buildApplicationShell(builder,parent,std::move(model),true,true);
}
}
