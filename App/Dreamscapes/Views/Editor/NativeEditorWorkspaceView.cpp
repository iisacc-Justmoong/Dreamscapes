#include "NativeEditorWorkspaceView.h"
#include "NativeEditorWorkspace.generated.h"

std::function<void(double,double)> NativeEditorWorkspaceBackend::sizeHandler(double maximumPanel,double toolbarWidth,double gaps) {
    const std::weak_ptr<dreamscapes::editor::WorkspaceModel> weak=model;
    return [weak,maximumPanel,toolbarWidth,gaps](double width,double height) {if (auto value=weak.lock()) value->sizeChanged(width,height,maximumPanel,toolbarWidth,gaps);};
}
std::function<void(double,double)> NativeEditorWorkspaceBackend::precisionSizeHandler(double panelBase,double panelInset,double toolbarWidth,double gaps) {
    return sizeHandler(panelBase-panelInset,toolbarWidth,gaps);
}
std::function<void(double,double)> NativeEditorWorkspaceBackend::canvasSizeHandler(double handleSize) {
    const std::weak_ptr<dreamscapes::editor::WorkspaceModel> weak=model;
    return [weak,handleSize](double width,double height) {if (auto value=weak.lock()) value->canvasSizeChanged(width,height,handleSize);};
}
void NativeEditorWorkspaceBackend::attachTimelineMenu(ii::gui::Widget menu,ii::gui::Widget anchor) {
    timelineMenu_=std::move(menu);timelineAnchor_=std::move(anchor);
}
void NativeEditorWorkspaceBackend::openTimelineMenu() {
    const auto anchor=timelineAnchor_.snapshot();
    if (anchor && anchor->visible && anchor->enabled) (void)timelineMenu_.open_for(timelineAnchor_,0,anchor->bounds.height);
}
namespace dreamscapes::editor {
ii::gui::WidgetInputHandler historyShortcuts(std::weak_ptr<WorkspaceModel> weak) {
    return [weak=std::move(weak)](const ii::gui::WidgetInput &event)->ii::core::Result<bool> {
        using Kind=ii::gui::WidgetInputKind;using Key=ii::gui::WidgetKey;
        if (event.kind!=Kind::key_down || event.text_input_active || event.alt) return false;
        const bool modifier=event.meta || event.control;
        const bool z=event.key==Key::character && (event.text=="z" || event.text=="Z");
        const bool y=event.key==Key::character && (event.text=="y" || event.text=="Y");
        const bool undo=event.key==Key::undo || (modifier && z && !event.shift);
        const bool redo=event.key==Key::redo || (modifier && ((z && event.shift) || y));
        if (!undo && !redo) return false;
        if (auto value=weak.lock()) {if (redo) value->redo();else value->undo();return true;}
        return false;
    };
}
std::shared_ptr<PanelSource> PanelSource::create(const std::shared_ptr<WorkspaceModel> &model) {
    auto source=std::shared_ptr<PanelSource>(new PanelSource);
    source->file_=filePanelSource(model->filePanel());source->layer_=layerPanelSource(model->layerPanel());
    source->canvas_=canvasPanelSource(model->canvasPanel());
    source->elements_=elementsPanelSource(model->elementsPanel());
    source->text_=textPanelSource(model->textTool());
    source->mask_=maskPanelSource(model->maskPanel());
    const std::weak_ptr<PanelSource> weak=source;
    const std::weak_ptr<WorkspaceModel> workspace=model;
    source->colorModel_=model->backgroundPanel.observe([weak,workspace](const auto &color,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->color_=color?backgroundPanelSource(color):nullptr;
            if (auto value=workspace.lock();value && value->activePanel.get()=="background-color")
                (void)self->current.set(self->color_?self->color_:self->mask_);
        }
    },true);
    source->audioModel_=model->audioPanel.observe([weak,workspace](const auto &audio,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->audio_=audio?audioPanelSource(audio):nullptr;
            if (auto value=workspace.lock();value && value->activePanel.get()=="audio")
                (void)self->current.set(self->audio_?self->audio_:self->layer_);
        }
    },true);
    source->lightModel_=model->lightPanel.observe([weak,workspace](const auto &light,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->light_=light?lightPanelSource(light):nullptr;
            if (auto value=workspace.lock();value && (value->activePanel.get()=="light" || value->activePanel.get()=="auto-enhance"))
                (void)self->current.set(self->light_?self->light_:self->layer_);
        }
    },true);
    source->effectsModel_=model->effectsPanel.observe([weak,workspace](const auto &effects,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->effects_=effects?effectsInspectorSource(effects):nullptr;
            if (auto value=workspace.lock();value && value->activePanel.get()=="effects")
                (void)self->current.set(self->effects_?self->effects_:self->layer_);
        }
    },true);
    source->brushModel_=model->brushPanel.observe([weak,workspace](const auto &brush,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->brush_=brush?brushPanelSource(brush):nullptr;
            (void)self->brushSurface.set(brush?brushSurfaceSource(brush):nullptr);
            if (auto value=workspace.lock();value && (value->activePanel.get()=="brush" || value->activePanel.get()=="eraser"))
                (void)self->current.set(self->brush_?self->brush_:self->layer_);
        }
    },true);
    source->externalModel_=model->externalPanel.observe([weak,workspace](const auto &panel,std::uint64_t) {
        if (auto self=weak.lock()) {
            self->external_=panel;
            if (auto value=workspace.lock();value && value->activePanel.get()=="external")
                (void)self->current.set(panel?panel:self->elements_);
        }
    },true);
    source->active_=model->activePanel.observe([weak](const std::string &panel,std::uint64_t) {
        if (auto self=weak.lock()) (void)self->current.set(panel=="file"?self->file_:panel=="canvas"?self->canvas_:
            panel=="elements"?self->elements_:panel=="text"?self->text_:panel=="mask"?self->mask_:panel=="background-color" && self->color_?self->color_:
            panel=="audio" && self->audio_?self->audio_:(panel=="light" || panel=="auto-enhance") && self->light_?self->light_:
            panel=="effects" && self->effects_?self->effects_:
            (panel=="brush" || panel=="eraser") && self->brush_?self->brush_:
            panel=="external" && self->external_?self->external_:self->layer_);
    },true);
    return source;
}
ii::core::Result<void> buildWorkspace(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,std::shared_ptr<WorkspaceModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Editor workspace requires a model");
    auto host=builder.content_host(parent,"editorWorkspaceHost");if (!host) return std::unexpected(host.error());
    if (auto flex=host->set_flex(1);!flex) return flex;
    // Ancestor input handling keeps text fields in charge of their own editing
    // while allowing native canvas and timeline focus to reach document history.
    if (auto shortcuts=host->set_input_handler(historyShortcuts(model));!shortcuts) return shortcuts;
    return host->set_content([host=*host,model=std::move(model)](ii::gui::WidgetBuilder &widgets) {
        using View=lvui_generated::NativeEditorWorkspace;
        std::shared_ptr<View::Scope> scope;
        auto factories=lvui::native::BackendFactories{}.with<NativeEditorWorkspaceBackend>([model]{return NativeEditorWorkspaceBackend(model);});
        if (auto built=View::build(widgets,{},[](auto &) {},&scope,factories);!built) return built;
        return widgets.on_publish([host,weak=std::weak_ptr(scope)] {
            if (auto owner=weak.lock()) {
                auto menu=host.content_item("timelineNewMenu"),anchor=host.content_item("timelineNewLayer");
                if (menu && anchor) owner->backend_0.attachTimelineMenu(*menu,*anchor);
            }
        });
    });
}
}
