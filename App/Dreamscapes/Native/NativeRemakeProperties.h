#pragma once

#include "NativeDocumentSession.h"
#include <iiGUI>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace dreamscapes::native {
// A document-scoped inspector draft. All document state is supplied by the
// session; drafts are isolated per board and discarded when the document is
// replaced. Execution and observer callbacks are restricted to its UI owner.
class RemakePropertiesModel final : public std::enable_shared_from_this<RemakePropertiesModel> {
  public:
    // Retain the injected session for the mounted panel and register observers.
    static std::shared_ptr<RemakePropertiesModel> create(std::shared_ptr<DocumentSession>,std::function<void()> close);
    // Draft edits have no document side effects until apply() succeeds.
    void editName(std::string);void editX(std::string);void editY(std::string);
    void editWidth(std::string);void editHeight(std::string);void editBackground(std::string);
    void setVisible(bool);
    // Reject invalid values or a stale board; commit the whole patch atomically.
    [[nodiscard]] ii::core::Result<void> apply();
    // Discard this board's draft and reload the current document values.
    void reset();
    // The callback may synchronously unmount this model.
    void close();
    void sizeChanged(double,double);
    ii::core::Observable<std::string> name,x,y,widthText,heightText,background,layerCount,status;
    ii::core::Observable<bool> visible{true},canApply{false},hasBoard{false};
    ii::core::Observable<double> width{1},height{1};
  private:
    struct Draft final {
        iiSharedCanvas::Artboard baseline;
        std::string name,x,y,width,height,background;
        bool visible=true,dirty=false;
    };
    RemakePropertiesModel(std::shared_ptr<DocumentSession>,std::function<void()>);
    void start();
    // Synchronize selection and clean drafts; dirty drafts retain their base.
    void refresh();
    void edit(std::string Draft::*,ii::core::Observable<std::string> &,std::string);
    std::shared_ptr<DocumentSession> document_;
    std::function<void()> close_;
    std::map<std::string,Draft,std::less<>> drafts_;
    std::uint64_t generation_=0;
    std::string selected_;
    ii::core::ObservableSubscription selectedObserver_,generationObserver_,revisionObserver_;
};
[[nodiscard]] ii::core::Result<void> buildRemakeProperties(ii::gui::WidgetBuilder &,ii::gui::Widget,
    std::shared_ptr<RemakePropertiesModel>);
}

// LVUI owns the adapter and model for the lifetime of its mounted scope.
class NativeRemakePropertiesBackend final {
  public:
    explicit NativeRemakePropertiesBackend(std::shared_ptr<dreamscapes::native::RemakePropertiesModel> value)
        :model(std::move(value)),name(model->name),x(model->x),y(model->y),widthText(model->widthText),
         heightText(model->heightText),background(model->background),layerCount(model->layerCount),status(model->status),
         visible(model->visible),canApply(model->canApply),hasBoard(model->hasBoard),width(model->width),height(model->height) {}
    void editName(std::string v){model->editName(std::move(v));}void editX(std::string v){model->editX(std::move(v));}
    void editY(std::string v){model->editY(std::move(v));}void editWidth(std::string v){model->editWidth(std::move(v));}
    void editHeight(std::string v){model->editHeight(std::move(v));}void editBackground(std::string v){model->editBackground(std::move(v));}
    void setVisible(bool v){model->setVisible(v);}void apply(){(void)model->apply();}void reset(){model->reset();}void close(){model->close();}
    void sizeChanged(double w,double h){model->sizeChanged(w,h);}
    std::shared_ptr<dreamscapes::native::RemakePropertiesModel> model;
    ii::core::Observable<std::string> &name,&x,&y,&widthText,&heightText,&background,&layerCount,&status;
    ii::core::Observable<bool> &visible,&canApply,&hasBoard;
    ii::core::Observable<double> &width,&height;
};
