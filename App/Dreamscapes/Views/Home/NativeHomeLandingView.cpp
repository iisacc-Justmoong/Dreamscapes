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
      hasLatest(model->hasLatest),hasPrompt(model->hasPrompt),hasMetadata(model->hasMetadata),showGenerationsEmpty(model->showGenerationsEmpty),
      showFilesEmpty(model->showFilesEmpty),canUseSettings(model->canUseSettings),heroWide(model->heroWide),hasError(workspace->hasError),
      latestName(model->latestName),latestPreview(model->latestPreview),latestPrompt(model->latestPrompt),latestMetadata(model->latestMetadata),
      generationsEmpty(model->generationsEmpty),filesEmpty(model->filesEmpty),error(workspace->error),generations(model->generations),files(model->files) {}
std::function<void(double,double)> NativeHomeLandingBackend::sizeHandler(double gap,double insetValue,double cardGap) {
    return [workspace=std::weak_ptr(workspace),model=std::weak_ptr(model),gap,insetValue,cardGap](double w,double h) {
        auto layout=workspace.lock(); auto landing=model.lock();
        if (layout && landing && layout->setViewport(w,h,gap,insetValue)) landing->resize(layout->contentWidth.get(),cardGap);
    };
}
std::function<void()> NativeHomeLandingBackend::openGeneration(std::string token) {
    return [model=std::weak_ptr(model),token=std::move(token)] {if(auto value=model.lock()) value->openGeneration(token);};
}
std::function<void()> NativeHomeLandingBackend::openFile(std::string token) {
    return [model=std::weak_ptr(model),token=std::move(token)] {if(auto value=model.lock()) value->openFile(token);};
}
