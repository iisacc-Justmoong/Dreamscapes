#include "NativeEffectsInspector.h"
#include "Dreamscapes/ViewModels/Native/JsonValue.h"
#include "NativeEffectsInspector.generated.h"
#include "Dreamscapes/ViewModels/Native/ViewValue.h"
#include <iiJson>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace dreamscapes::editor {
EffectsInspectorModel::EffectsInspectorModel(std::shared_ptr<native::DocumentSession> document,std::shared_ptr<LightPanelModel> controller)
    :available(controller->available),busy(controller->busy),canPreview(controller->canPreview),canApply(controller->canApply),
     status(controller->status),availability(controller->availability),title(document->title),previewImage(controller->previewImage),
     document_(std::move(document)),controller_(std::move(controller)) {}
std::shared_ptr<EffectsInspectorModel> EffectsInspectorModel::create(std::shared_ptr<native::DocumentSession> document,
    ii::runtime::EventLoop &loop,std::shared_ptr<iiSharedCanvas::FrameRenderExecutor> worker,
    std::string_view controls,std::string_view defaults) {
    if (!document || !worker) throw std::invalid_argument("Effects inspector requires a document and worker");
    const auto catalog=dreamscapes::vm::parseJson(controls),design=dreamscapes::vm::parseJson(defaults);
    if (!catalog || !design) throw std::invalid_argument("Invalid effects control catalog");
    const auto &groups=vm::array(*catalog);
    const auto group=std::ranges::find_if(groups,[](const auto &item){return vm::text(vm::get(item,"key"))=="effects";});
    if (group==groups.end()) throw std::invalid_argument("Effects controls are missing");
    const auto &fields=vm::array(vm::get(*group,"fields"));
    const auto field=std::ranges::find_if(fields,[](const auto &item){return vm::text(vm::get(item,"id"))=="field-5";});
    if (field==fields.end()) throw std::invalid_argument("Gaussian radius control is missing");
    const auto &value=vm::get(*design,"gaussianBlur");
    GaussianControl control{vm::text(vm::get(value,"label")),vm::text(vm::get(value,"unit")),
        vm::number(vm::get(*field,"minimum"),std::numeric_limits<double>::quiet_NaN()),
        vm::number(vm::get(*field,"maximum"),std::numeric_limits<double>::quiet_NaN()),
        vm::number(vm::get(*field,"step"),std::numeric_limits<double>::quiet_NaN()),
        vm::number(vm::get(value,"initial"),std::numeric_limits<double>::quiet_NaN())};
    auto controller=LightPanelModel::createGaussian(document,loop,std::move(worker),std::move(control));
    auto model=std::shared_ptr<EffectsInspectorModel>(new EffectsInspectorModel(std::move(document),std::move(controller)));
    model->start();return model;
}
void EffectsInspectorModel::start() {
    const std::weak_ptr<EffectsInspectorModel> weak=shared_from_this();
    auto changed=[weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->updateTarget();};
    boardObserver_=document_->selectedArtboard.observe(changed);selectionObserver_=document_->selectedLayer.observe(changed);
    generationObserver_=document_->documentGeneration.observe(changed);revisionObserver_=document_->revision.observe(changed);
    updateTarget();
}
EffectsInspectorModel::~EffectsInspectorModel(){if(active_)try{close();}catch(...){}}
void EffectsInspectorModel::updateTarget() {
    if (!active_) return;
    const auto *doc=document_->document();
    const auto *board=doc?iiSharedCanvas::findArtboard(*doc,document_->selectedArtboard.get()):nullptr;
    (void)hasBoard.set(board!=nullptr);
    const auto name=board?board->name:std::string{};(void)boardName.set(name);
    (void)target.set(board?name+(document_->hasCurrentLayerSelection()?" · Selected layer":" · No layer selected"):"Select an artboard");
}
void EffectsInspectorModel::setVisible(bool value){if(active_)controller_->setVisible(value);}
void EffectsInspectorModel::setViewport(double w,double h){if(active_)controller_->setViewport(w,h);}
void EffectsInspectorModel::sizeChanged(double w,double h,double inset){
    if(!active_ || !std::isfinite(w) || !std::isfinite(h) || !std::isfinite(inset) || w<0 || h<0 || inset<0 || w>8192 || h>8192)return;
    (void)width.set(w);(void)height.set(h);(void)contentWidth.set(std::max(1.0,w-inset));
}
ii::core::Result<void> EffectsInspectorModel::requestPreview(){
    if(!active_ || !hasBoard.get())return ii::core::fail(ii::core::ErrorCode::unsupported,"Select an artboard first");
    return controller_->requestPreview();
}
ii::core::Result<void> EffectsInspectorModel::apply(){
    if(!active_ || !hasBoard.get())return ii::core::fail(ii::core::ErrorCode::unsupported,"Select an artboard first");
    return controller_->apply();
}
void EffectsInspectorModel::close(){
    if(!active_)return;active_=false;
    boardObserver_={};selectionObserver_={};generationObserver_={};revisionObserver_={};controller_->close();
}
ii::core::Result<void> buildEffectsInspector(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,std::shared_ptr<EffectsInspectorModel> model){
    if(!model)return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Effects inspector requires a model");
    auto host=builder.content_host(parent,"effectsInspectorHost");if(!host)return std::unexpected(host.error());
    if(auto flex=host->set_flex(1);!flex)return flex;
    return host->set_content([model=std::move(model)](ii::gui::WidgetBuilder &widgets){
        auto factories=lvui::native::BackendFactories{}.with<NativeEffectsInspectorBackend>([model]{return NativeEffectsInspectorBackend(model);});
        return lvui_generated::NativeEffectsInspector::build(widgets,{},[](auto &){},nullptr,factories);
    });
}
std::shared_ptr<ii::gui::NativeViewSource> effectsInspectorSource(std::shared_ptr<EffectsInspectorModel> model){
    return ii::gui::compiled_view_source([model=std::move(model)](ii::gui::WidgetBuilder &builder){return buildEffectsInspector(builder,{},model);});
}
}
std::function<void(double,double)> NativeEffectsInspectorBackend::sizeHandler(double inset){
    return [weak=std::weak_ptr(model),inset](double w,double h){if(auto value=weak.lock())value->sizeChanged(w,h,inset);};
}
