#pragma once
#include "NativeHomeLanding.h"
#include "NativeHomeWorkspace.h"
#include <LVUI>
#include <iiGUI>

namespace dreamscapes::home {
// Mounts the compiled LVUI tree with explicitly supplied session models and
// image resolver. The builder retains these inputs for the view's lifetime.
[[nodiscard]] ii::core::Result<void> buildHomeLanding(ii::gui::WidgetBuilder &, ii::gui::Widget,
    std::shared_ptr<HomeWorkspaceModel>, std::shared_ptr<HomeLandingModel>,
    std::shared_ptr<const lvui::native::ImageResolver<ii::gui::RasterImage>>);
}
class NativeHomeLandingBackend final {
  public:
    NativeHomeLandingBackend(std::shared_ptr<dreamscapes::home::HomeWorkspaceModel>,
                             std::shared_ptr<dreamscapes::home::HomeLandingModel>);
    std::shared_ptr<dreamscapes::home::HomeWorkspaceModel> workspace;
    std::shared_ptr<dreamscapes::home::HomeLandingModel> model;
    std::shared_ptr<ii::gui::NativeViewSource> sidebar, composer;
    ii::core::Observable<double> &windowWidth,&windowHeight,&sidebarWidth,&viewportWidth,&contentWidth,&inset,&composerHeight;
    ii::core::Observable<double> &cardWidth,&cardHeight,&heroImageWidth,&heroHeight;
    ii::core::Observable<bool> &hasLatest,&hasPrompt,&hasMetadata,&hasModel,&hasResolution,&hasAspectRatio,&hasSeed,&hasModified,
        &showGenerationsEmpty,&showFilesEmpty,&canUseSettings,&heroWide,&hasError;
    ii::core::Observable<std::string> &latestName,&latestPreview,&latestPrompt,&latestMetadata,&generationsEmpty,&filesEmpty,&error;
    ii::core::Observable<std::string> &latestStatus,&latestModel,&latestResolution,&latestAspectRatio,&latestSeed,&latestModified;
    ii::core::Observable<std::vector<dreamscapes::home::HomeLandingCard>> &generations,&files;
    // Weak captures keep retired view models from receiving layout or clicks.
    // Metric values are injected from LVUI rather than duplicated as app tokens.
    [[nodiscard]] std::function<void(double,double)> sizeHandler(double gap,double inset,double cardGap,double heroInset,double heroGap);
    [[nodiscard]] std::function<void()> openGeneration(std::string token);
    [[nodiscard]] std::function<void()> openFile(std::string token);
    void openLatest() { model->openLatest(); }
    void useSettings() { model->useLatestSettings(); }
    void browseGenerations() { model->browseGenerations(); }
    void browseFiles() { model->browseFiles(); }
    void newCanvas() { (void)workspace->newCanvas(); }
    void openCanvas() { (void)workspace->openFile(); }
};
