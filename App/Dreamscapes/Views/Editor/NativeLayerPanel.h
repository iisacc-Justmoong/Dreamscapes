#pragma once
#include "Dreamscapes/Native/NativeDocumentSession.h"
#include "NativeHistogram.h"
#include <iiSDKCore>
#include <LVUI>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace dreamscapes::editor {
struct LayerBlendOption final {
    std::string key,label;
    bool operator==(const LayerBlendOption &) const = default;
};
struct LayerInformationRow final {
    std::string id,label,value;
    bool operator==(const LayerInformationRow &) const = default;
};
class LayerPanelModel final : public std::enable_shared_from_this<LayerPanelModel> {
  public:
    static std::shared_ptr<LayerPanelModel> create(std::shared_ptr<native::DocumentSession>);
    [[nodiscard]] ii::core::Result<void> editOpacityText(std::string);
    [[nodiscard]] ii::core::Result<void> commitOpacity();
    [[nodiscard]] ii::core::Result<void> moveOpacity(double);
    [[nodiscard]] ii::core::Result<void> chooseBlend(std::string_view);
    [[nodiscard]] ii::core::Result<void> createLayer(iiSharedCanvas::LayerKind);
    [[nodiscard]] ii::core::Result<void> duplicateSelected();
    // Moves the selected layer one row within the current board projection.
    [[nodiscard]] ii::core::Result<void> moveSelected(int direction);
    [[nodiscard]] ii::core::Result<void> removeSelected();
    [[nodiscard]] ii::core::Result<void> showLayer();
    [[nodiscard]] ii::core::Result<void> showInformation();
    [[nodiscard]] ii::core::Result<void> showHistogram();
    [[nodiscard]] ii::core::Result<void> selectHistogram(HistogramChannel);
    void setHistogram(std::shared_ptr<HistogramModel>);
    void setVisible(bool);
    void sizeChanged(double,double,double horizontalInset);
    std::shared_ptr<native::DocumentSession> document() const {return document_;}
    ii::core::Observable<bool> hasSelection{false},canDuplicate{false},canMoveUp{false},canMoveDown{false},
        layerMode{true},informationMode{false},histogramMode{false};
    ii::core::Observable<bool> histogramHasPlot{false},histogramBusy{false},histogramRgb{true},histogramRed{false},histogramGreen{false},histogramBlue{false};
    ii::core::Observable<std::shared_ptr<const ii::gui::RasterImage>> histogramPlot;
    ii::core::Observable<std::string> histogramSummary,histogramStatus;
    ii::core::Observable<double> width{lvui::SliderConfiguration{}.width},height{1},
        contentWidth{lvui::SliderConfiguration{}.width},fieldWidth{lvui::ComboBoxConfiguration{}.width},
        blendWidth{lvui::ComboBoxConfiguration{}.width},opacity{0};
    ii::core::Observable<std::string> selectedName,selectedLabel,opacityText,blend,status,viewTitle{"Layer"};
    ii::core::Observable<std::vector<LayerBlendOption>> blends;
    ii::core::Observable<std::vector<LayerInformationRow>> information;
  private:
    explicit LayerPanelModel(std::shared_ptr<native::DocumentSession>);
    void start();
    void synchronize();
    [[nodiscard]] ii::core::Result<void> writable() const;
    const std::thread::id owner_=std::this_thread::get_id();
    std::shared_ptr<native::DocumentSession> document_;
    ii::core::ObservableSubscription selectionObserver_,revisionObserver_,generationObserver_,frameObserver_;
    std::vector<ii::core::ObservableSubscription> histogramObservers_;
    std::shared_ptr<HistogramModel> histogram_;
    std::string currentId_;
    double acceptedOpacity_=0;
    bool editing_=false,synchronizing_=false,pending_=false,visible_=false;
};
}
