#include "NativeHomeLandingView.h"
#include "NativeHomeLanding.generated.h"

namespace dreamscapes::home {
ii::core::Result<void> buildHomeLanding(ii::gui::WidgetBuilder &widgets, ii::gui::Widget parent,
        std::shared_ptr<HomeWorkspaceModel> workspace, std::shared_ptr<HomeLandingModel> model,
        std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>> images) {
    if (!workspace || !workspace->active() || !model)
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Home landing requires active models");
    auto factories=lvui::native::BackendFactories{}.with<NativeHomeLandingBackend>([workspace,model] {
        return NativeHomeLandingBackend(workspace,model);
    });
    return lvui_generated::NativeHomeLanding::build(widgets,parent,[images](auto &owner) {
        (void)owner.image_services->resolver.set(images);
    },nullptr,factories);
}
}
NativeHomeLandingBackend::NativeHomeLandingBackend(std::shared_ptr<dreamscapes::home::HomeWorkspaceModel> w,
        std::shared_ptr<dreamscapes::home::HomeLandingModel> m)
    : workspace(std::move(w)),model(std::move(m)),sidebar(workspace->sources.sidebar),composer(workspace->sources.composer),
      windowWidth(workspace->windowWidth),windowHeight(workspace->windowHeight),sidebarWidth(workspace->sidebarWidth),
      viewportWidth(workspace->viewportWidth),contentWidth(workspace->contentWidth),inset(workspace->inset),composerHeight(workspace->composerHeight),
      cardWidth(model->cardWidth),cardHeight(model->cardHeight),heroImageWidth(model->heroImageWidth),heroHeight(model->heroHeight),
      hasLatest(model->hasLatest),hasPrompt(model->hasPrompt),hasMetadata(model->hasMetadata),hasModel(model->hasModel),
      hasResolution(model->hasResolution),hasAspectRatio(model->hasAspectRatio),hasSeed(model->hasSeed),hasModified(model->hasModified),
      showGenerationsEmpty(model->showGenerationsEmpty),
      showFilesEmpty(model->showFilesEmpty),canUseSettings(model->canUseSettings),heroWide(model->heroWide),hasError(workspace->hasError),
      latestName(model->latestName),latestPreview(model->latestPreview),latestPrompt(model->latestPrompt),latestMetadata(model->latestMetadata),
      generationsEmpty(model->generationsEmpty),filesEmpty(model->filesEmpty),error(workspace->error),
      latestStatus(model->latestStatus),latestModel(model->latestModel),latestResolution(model->latestResolution),
      latestAspectRatio(model->latestAspectRatio),latestSeed(model->latestSeed),latestModified(model->latestModified),
      generations(model->generations),files(model->files) {}
std::function<void(double,double)> NativeHomeLandingBackend::sizeHandler(double gap,double insetValue,double cardGap,double heroInset,double heroGap) {
    return [workspace=std::weak_ptr(workspace),model=std::weak_ptr(model),gap,insetValue,cardGap,heroInset,heroGap](double w,double h) {
        auto layout=workspace.lock(); auto landing=model.lock();
        if (layout && landing && layout->setViewport(w,h,gap,insetValue))
            landing->resize(layout->contentWidth.get(),cardGap,heroInset,heroGap);
    };
}
std::function<void()> NativeHomeLandingBackend::openGeneration(std::string token) {
    return [model=std::weak_ptr(model),token=std::move(token)] {if(auto value=model.lock()) value->openGeneration(token);};
}
std::function<void()> NativeHomeLandingBackend::openFile(std::string token) {
    return [model=std::weak_ptr(model),token=std::move(token)] {if(auto value=model.lock()) value->openFile(token);};
}
