#pragma once

#include "NativeArtboardExportService.h"
#include <iiGUI>
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dreamscapes::native {
// Figma-sourced presentation choices are injected as data, independently of
// both the document and the renderer. Codec availability is supplied by the
// window composition so unavailable video output remains disabled.
struct RemakeExportProfile final {
    std::string id,label,layout,format;
    // Missing extent preserves the source size instead of inventing a
    // platform requirement. The document remains the owner of its artboards.
    std::optional<iiSharedCanvas::CanvasExtent> extent;
};
[[nodiscard]] ii::core::Result<std::vector<RemakeExportProfile>> parseRemakeExportProfiles(std::string_view);
class RemakeExportModel;
// One selectable row borrows no document storage; it retains only its ID and
// presentation values, and notifies the owning model after user selection.
struct RemakeExportRow final {
    std::string id,name,dimensions;
    ii::core::Observable<bool> included{true};
    std::weak_ptr<RemakeExportModel> owner;
    void setIncluded(bool);
};
// Presentation state for the Figma export panel. Document and export service
// lifetimes are injected; selection never mutates the canvas document.
class RemakeExportModel final : public std::enable_shared_from_this<RemakeExportModel> {
  public:
    static std::shared_ptr<RemakeExportModel> create(std::shared_ptr<DocumentSession>,
        std::shared_ptr<ArtboardExportService>,std::function<void()> cancel,std::vector<RemakeExportProfile> = {},bool videoAvailable=false);
    [[nodiscard]] ii::core::Result<void> requestExport();
    [[nodiscard]] ii::core::Result<void> selectProfile(int);
    [[nodiscard]] ii::core::Result<void> review();
    void backToSelection();
    void setNumbered(bool);
    void cancel();
    void sizeChanged(double,double);
    void selectionChanged();
    ii::core::Observable<std::vector<std::shared_ptr<RemakeExportRow>>> rows;
    ii::core::Observable<std::string> selectionLabel,status,outputLabel{"Original size"},formatLabel{"PNG"},filesLabel,
        layoutLabel,profileStatus;
    ii::core::Observable<std::vector<std::string>> profileNames;
    ii::core::Observable<int> profileIndex{0};
    ii::core::Observable<std::size_t> selectedCount{0};
    ii::core::Observable<bool> canExport{false},numbered{false},reviewing{false};
    ii::core::Observable<double> width{ii::gui::HostOptions{}.size.width},height{ii::gui::HostOptions{}.size.height};
    ii::core::Observable<std::string> &title;
  private:
    RemakeExportModel(std::shared_ptr<DocumentSession>,std::shared_ptr<ArtboardExportService>,std::function<void()>,
                      std::vector<RemakeExportProfile>,bool videoAvailable);
    void start();
    void updateRows(const std::vector<DocumentArtboardRow> &);
    std::shared_ptr<DocumentSession> document_;
    std::shared_ptr<ArtboardExportService> exporter_;
    std::function<void()> cancel_;
    std::vector<RemakeExportProfile> profiles_;
    bool videoAvailable_=false;
    ii::core::ObservableSubscription boardsObserver_,busyObserver_,availableObserver_,statusObserver_;
};
[[nodiscard]] ii::core::Result<void> buildRemakeExport(ii::gui::WidgetBuilder &,ii::gui::Widget,
                                                       std::shared_ptr<RemakeExportModel>);
} // namespace dreamscapes::native

// The generated scope retains the presentation model for the mounted view.
class NativeRemakeExportBackend final {
  public:
    explicit NativeRemakeExportBackend(std::shared_ptr<dreamscapes::native::RemakeExportModel> source)
        :model(std::move(source)),rows(model->rows),selectionLabel(model->selectionLabel),status(model->status),
         outputLabel(model->outputLabel),formatLabel(model->formatLabel),filesLabel(model->filesLabel),layoutLabel(model->layoutLabel),
         profileStatus(model->profileStatus),profileNames(model->profileNames),profileIndex(model->profileIndex),
         title(model->title),canExport(model->canExport),numbered(model->numbered),reviewing(model->reviewing),width(model->width),height(model->height) {}
    void sizeChanged(double width,double height){model->sizeChanged(width,height);}
    void startExport(){(void)model->requestExport();}
    void selectProfile(int index){(void)model->selectProfile(index);}
    void setNumbered(bool value){model->setNumbered(value);}
    void review(){(void)model->review();}
    void backToSelection(){model->backToSelection();}
    void cancel(){model->cancel();}
    std::shared_ptr<dreamscapes::native::RemakeExportModel> model;
    ii::core::Observable<std::vector<std::shared_ptr<dreamscapes::native::RemakeExportRow>>> &rows;
    ii::core::Observable<std::string> &selectionLabel,&status,&outputLabel,&formatLabel,&filesLabel,&layoutLabel,&profileStatus,&title;
    ii::core::Observable<std::vector<std::string>> &profileNames;
    ii::core::Observable<int> &profileIndex;
    ii::core::Observable<bool> &canExport,&numbered,&reviewing;
    ii::core::Observable<double> &width,&height;
};
