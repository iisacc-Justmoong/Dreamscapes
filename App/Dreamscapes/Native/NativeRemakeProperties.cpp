#include "NativeRemakeProperties.h"
#include "NativeRemakeProperties.generated.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace dreamscapes::native {
namespace {
std::string hexColor(std::uint32_t value){char text[9];std::snprintf(text,sizeof(text),"%08X",static_cast<unsigned>(value));return text;}
template<class T>bool integer(std::string_view text,T &result,int base=10){
    if(text.empty())return false;
    auto parsed=std::from_chars(text.data(),text.data()+text.size(),result,base);
    return parsed.ec==std::errc{} && parsed.ptr==text.data()+text.size();
}
}
RemakePropertiesModel::RemakePropertiesModel(std::shared_ptr<DocumentSession> document,std::function<void()> close)
    :document_(std::move(document)),close_(std::move(close)) {
    if(!document_)throw std::invalid_argument("Artboard properties require a document");
}
std::shared_ptr<RemakePropertiesModel> RemakePropertiesModel::create(std::shared_ptr<DocumentSession> document,std::function<void()> close){
    auto value=std::shared_ptr<RemakePropertiesModel>(new RemakePropertiesModel(std::move(document),std::move(close)));
    value->start();return value;
}
void RemakePropertiesModel::start(){
    const std::weak_ptr<RemakePropertiesModel> weak=shared_from_this();
    selectedObserver_=document_->selectedArtboard.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    generationObserver_=document_->documentGeneration.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    revisionObserver_=document_->revision.observe([weak](const auto &,std::uint64_t){if(auto self=weak.lock())self->refresh();});
    refresh();
}
void RemakePropertiesModel::refresh(){
    const auto currentGeneration=document_->documentGeneration.get();
    if(generation_!=currentGeneration){generation_=currentGeneration;drafts_.clear();selected_.clear();(void)status.set({});}
    const auto snapshot=document_->snapshot();const auto id=document_->selectedArtboard.get();
    const auto *board=snapshot?iiSharedCanvas::findArtboard(*snapshot,id):nullptr;
    if(!board){selected_.clear();(void)hasBoard.set(false);(void)canApply.set(false);return;}
    if(selected_!=id){selected_=id;(void)status.set({});}
    auto [it,created]=drafts_.try_emplace(id);
    auto &draft=it->second;
    if(created || !draft.dirty){
        draft.baseline=*board;draft.name=board->name;
        draft.x=std::to_string(board->region.origin.x);draft.y=std::to_string(board->region.origin.y);
        draft.width=std::to_string(board->region.extent.width);draft.height=std::to_string(board->region.extent.height);
        draft.background=hexColor(board->backgroundArgb);draft.visible=board->visible;draft.dirty=false;
    }
    const auto count=std::ranges::count_if(snapshot->layers,[&](const auto &layer){
        return iiSharedCanvas::layerProperties(layer).artboardId==std::optional<std::string>{id};
    });
    (void)name.set(draft.name);(void)x.set(draft.x);(void)y.set(draft.y);(void)widthText.set(draft.width);
    (void)heightText.set(draft.height);(void)background.set(draft.background);(void)visible.set(draft.visible);
    (void)layerCount.set(std::to_string(count));(void)hasBoard.set(true);(void)canApply.set(draft.dirty);
}
void RemakePropertiesModel::edit(std::string Draft::*member,ii::core::Observable<std::string> &field,std::string value){
    const auto keepAlive=shared_from_this();
    const auto found=drafts_.find(selected_);if(found==drafts_.end())return;
    found->second.*member=value;found->second.dirty=true;(void)field.set(std::move(value));(void)canApply.set(true);
}
void RemakePropertiesModel::editName(std::string v){edit(&Draft::name,name,std::move(v));}
void RemakePropertiesModel::editX(std::string v){edit(&Draft::x,x,std::move(v));}
void RemakePropertiesModel::editY(std::string v){edit(&Draft::y,y,std::move(v));}
void RemakePropertiesModel::editWidth(std::string v){edit(&Draft::width,widthText,std::move(v));}
void RemakePropertiesModel::editHeight(std::string v){edit(&Draft::height,heightText,std::move(v));}
void RemakePropertiesModel::editBackground(std::string v){edit(&Draft::background,background,std::move(v));}
void RemakePropertiesModel::setVisible(bool value){
    const auto keepAlive=shared_from_this();
    const auto found=drafts_.find(selected_);if(found==drafts_.end())return;
    found->second.visible=value;found->second.dirty=true;(void)visible.set(value);(void)canApply.set(true);
}
ii::core::Result<void> RemakePropertiesModel::apply(){
    const auto keepAlive=shared_from_this();
    const auto found=drafts_.find(selected_);const auto snapshot=document_->snapshot();
    if(found==drafts_.end() || !snapshot || generation_!=document_->documentGeneration.get())
        return ii::core::fail(ii::core::ErrorCode::closed,"Select an artboard first");
    const auto *board=iiSharedCanvas::findArtboard(*snapshot,selected_);
    if(!board || *board!=found->second.baseline){
        (void)status.set("Artboard changed; review the current properties before applying");
        return ii::core::fail(ii::core::ErrorCode::busy,status.get());
    }
    const auto &draft=found->second;std::int32_t ox=0,oy=0,w=0,h=0;std::uint32_t color=0;
    auto colorText=std::string_view(draft.background);if(colorText.starts_with('#'))colorText.remove_prefix(1);
    if(!integer(draft.x,ox) || !integer(draft.y,oy) || !integer(draft.width,w) || !integer(draft.height,h) ||
       w<=0 || h<=0 || colorText.size()!=8 || !integer(colorText,color,16)){
        (void)status.set("Enter valid coordinates, positive sizes and an 8-digit ARGB color");
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,status.get());
    }
    const auto id=selected_;
    ArtboardPropertiesPatch patch{.name=draft.name,.region=iiSharedCanvas::CanvasRegion{{ox,oy},{w,h}},
                                  .backgroundArgb=color,.visible=draft.visible};
    auto result=document_->setArtboardProperties(id,patch);
    if(!result){(void)status.set(result.error().message);return result;}
    drafts_.erase(id);(void)status.set({});refresh();return {};
}
void RemakePropertiesModel::reset(){const auto keepAlive=shared_from_this();drafts_.erase(selected_);(void)status.set({});refresh();}
void RemakePropertiesModel::close(){const auto keepAlive=shared_from_this();auto action=close_;if(action)action();}
void RemakePropertiesModel::sizeChanged(double w,double h){
    const auto keepAlive=shared_from_this();
    if(std::isfinite(w) && std::isfinite(h) && w>=0 && h>=0){(void)width.set(w);(void)height.set(h);}
}
ii::core::Result<void> buildRemakeProperties(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
    std::shared_ptr<RemakePropertiesModel> model){
    if(!model)return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Artboard properties require a model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakePropertiesBackend>([model]{return NativeRemakePropertiesBackend(model);});
    return lvui_generated::NativeRemakeProperties::build(builder,parent,[](auto &){},nullptr,factories);
}
}
