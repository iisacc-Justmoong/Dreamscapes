#include "NativeRemakeExport.h"
#include "Dreamscapes/ViewModels/Native/JsonValue.h"
#include "NativeRemakeExport.generated.h"
#include "Dreamscapes/ViewModels/Native/ViewValue.h"
#include <LVUI>
#include <iiJson>
#include <iiVisualCodec/ImageCodec.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <set>

namespace dreamscapes::native {
ii::core::Result<std::vector<RemakeExportProfile>> parseRemakeExportProfiles(std::string_view input) {
    const auto parsed=dreamscapes::vm::parseJson(input);
    if (!parsed || !vm::has(*parsed,"profiles"))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Export profiles are unavailable");
    std::vector<RemakeExportProfile> result;std::set<std::string,std::less<>> identifiers;
    const ii::visual::image::Limits limits;
    for (const auto &value:vm::array(vm::get(*parsed,"profiles"))) {
        RemakeExportProfile profile{vm::text(vm::get(value,"id")),vm::text(vm::get(value,"label")),
            vm::text(vm::get(value,"layout")),vm::text(vm::get(value,"format")),{}};
        const auto invalid=std::numeric_limits<double>::quiet_NaN();
        const double w=vm::number(vm::get(value,"width"),invalid),h=vm::number(vm::get(value,"height"),invalid);
        const bool originalSize=w==0 && h==0;
        if (profile.id.empty() || profile.label.empty() || profile.layout.empty() || !vm::has(value,"width") || !vm::has(value,"height") ||
            (profile.format!="png" && profile.format!="mp4") || !identifiers.insert(profile.id).second ||
            !std::isfinite(w) || !std::isfinite(h) || (!originalSize && (w<1 || h<1)) || std::trunc(w)!=w || std::trunc(h)!=h ||
            w>limits.dimension || h>limits.dimension || w*h>double(limits.pixel_bytes/4))
            return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Invalid export profile");
        if (!originalSize) {
            iiSharedCanvas::CanvasExtent extent;
            extent.width=static_cast<decltype(extent.width)>(w);extent.height=static_cast<decltype(extent.height)>(h);
            profile.extent=extent;
        }
        result.push_back(std::move(profile));
    }
    if (result.empty()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"No export profiles are available");
    return result;
}
void RemakeExportRow::setIncluded(bool value) {if (auto model=owner.lock()) model->setIncluded(*this,value);}
void RemakeExportRow::moveFrame(double value) {if (auto model=owner.lock()) model->setFrame(*this,value);}
RemakeExportModel::RemakeExportModel(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<ArtboardExportService> exporter,std::function<void()> cancel,std::vector<RemakeExportProfile> profiles,bool videoAvailable)
    :title(document->title),document_(std::move(document)),exporter_(std::move(exporter)),cancel_(std::move(cancel)),
     profiles_(std::move(profiles)),videoAvailable_(videoAvailable) {}
std::shared_ptr<RemakeExportModel> RemakeExportModel::create(std::shared_ptr<DocumentSession> document,
    std::shared_ptr<ArtboardExportService> exporter,std::function<void()> cancel,std::vector<RemakeExportProfile> profiles,bool videoAvailable) {
    if (!document || !exporter) throw std::invalid_argument("Export panel requires a document and export service");
    auto model=std::shared_ptr<RemakeExportModel>(new RemakeExportModel(std::move(document),std::move(exporter),std::move(cancel),std::move(profiles),videoAvailable));
    model->start();return model;
}
void RemakeExportModel::start() {
    std::vector<std::string> names{"Original"};
    for (const auto &profile:profiles_) names.push_back(profile.label);
    (void)profileNames.set(std::move(names));(void)formatNames.set({"Image (PNG)","Video (MP4)"});
    const std::weak_ptr<RemakeExportModel> weak=shared_from_this();
    generationObserver_=document_->documentGeneration.observe([weak](auto,std::uint64_t){
        if(auto value=weak.lock()){
            value->selectionOrder_.clear();(void)value->rows.set({});
            // The projected canvas rows may compare equal across documents, in
            // which case their observable does not send a second notification.
            value->updateRows(value->document_->artboards.get());
            for (const auto &row:value->rows.get()) (void)row->frameValue.set(1);
            value->selectionChanged();
        }
    });
    boardsObserver_=document_->artboards.observe([weak](const auto &boards,std::uint64_t){if(auto value=weak.lock())value->updateRows(boards);},true);
    frameCountObserver_=document_->frameCount.observe([weak](auto,std::uint64_t){if(auto value=weak.lock())value->selectionChanged();});
    busyObserver_=exporter_->busy.observe([weak](bool,std::uint64_t){if(auto value=weak.lock())value->selectionChanged();});
    availableObserver_=exporter_->available.observe([weak](bool,std::uint64_t){if(auto value=weak.lock())value->selectionChanged();});
    statusObserver_=exporter_->status.observe([weak](const auto &message,std::uint64_t){if(auto value=weak.lock())(void)value->status.set(message);},true);
    selectionChanged();
}
void RemakeExportModel::updateRows(const std::vector<DocumentArtboardRow> &boards) {
    const auto previous=rows.get();std::vector<std::shared_ptr<RemakeExportRow>> result;result.reserve(boards.size());
    const auto initial=double(std::max<std::int64_t>(1,document_->frame.get()+1));
    for (const auto &board:boards) {
        auto row=std::make_shared<RemakeExportRow>();row->id=board.token;row->name=board.name;row->dimensions=board.dimensions;row->owner=shared_from_this();
        const auto found=std::ranges::find_if(previous,[&](const auto &item){return item->id==board.token;});
        if (found!=previous.end()) {(void)row->included.set((*found)->included.get());(void)row->frameValue.set((*found)->frameValue.get());}
        else (void)row->frameValue.set(initial);
        result.push_back(std::move(row));
    }
    std::erase_if(selectionOrder_,[&](const auto &id){return std::ranges::none_of(result,[&](const auto &row){return row->id==id && row->included.get();});});
    (void)rows.set(std::move(result));selectionChanged();
}
void RemakeExportModel::setIncluded(RemakeExportRow &row,bool value) {
    if (row.included.get()==value || std::ranges::none_of(rows.get(),[&](const auto &item){return item.get()==&row;})) return;
    if (value) selectionOrder_.push_back(row.id);
    else std::erase(selectionOrder_,row.id);
    (void)row.included.set(value);selectionChanged();
}
void RemakeExportModel::setFrame(RemakeExportRow &row,double value) {
    if (!std::isfinite(value) || std::ranges::none_of(rows.get(),[&](const auto &item){return item.get()==&row;})) return;
    const auto maximum=double(std::max<std::int64_t>(1,document_->frameCount.get()));
    (void)row.frameValue.set(std::round(std::clamp(value,1.0,maximum)));selectionChanged();
}
void RemakeExportModel::selectionChanged() {
    const auto count=selectionOrder_.size();
    const auto frameCount=std::max<std::int64_t>(1,document_->frameCount.get());
    for (const auto &row:rows.get()) {
        const auto found=std::ranges::find(selectionOrder_,row->id);
        const auto position=found==selectionOrder_.end()?std::size_t{0}:std::size_t(found-selectionOrder_.begin())+1;
        std::string number=position?std::to_string(position):std::string{};
        if (number.size()==1) number.insert(number.begin(),'0');
        (void)row->label.set(position?number+" · "+row->name:row->name);
        (void)row->frameMaximum.set(double(frameCount));
        const auto frame=std::clamp(std::llround(row->frameValue.get()),1LL,static_cast<long long>(frameCount));
        (void)row->frameValue.set(double(frame));
        (void)row->frameLabel.set("Frame "+std::to_string(frame)+" / "+std::to_string(frameCount));
        (void)row->showFrame.set(position && formatIndex.get()==0 && frameCount>1);
    }
    (void)selectedCount.set(count);(void)selectionLabel.set(std::to_string(count)+(count==1?" canvas":" canvases"));
    (void)formatLabel.set(formatIndex.get()==1?"MP4":"PNG");
    (void)filesLabel.set(std::to_string(count)+" "+formatLabel.get()+(count==1?" file":" files"));
    std::string explanation;
    if (formatIndex.get()==1 && !videoAvailable_) explanation="Video export is not available";
    else if (formatIndex.get()==1) explanation="Video includes audible timeline audio when present.";
    (void)profileStatus.set(std::move(explanation));
    (void)canExport.set(count>0 && (formatIndex.get()==0 || videoAvailable_) && exporter_->available.get() && !exporter_->busy.get());
}
ii::core::Result<void> RemakeExportModel::selectProfile(int index) {
    if (index<0 || std::size_t(index)>profiles_.size())
        return ii::core::fail(ii::core::ErrorCode::out_of_range,"Export profile is unavailable");
    (void)profileIndex.set(index);
    const auto *profile=index?&profiles_[std::size_t(index)-1]:nullptr;
    (void)outputLabel.set(profile && profile->extent?std::to_string(profile->extent->width)+" × "+std::to_string(profile->extent->height):"Original size");
    (void)layoutLabel.set(profile?profile->layout:std::string{});
    selectionChanged();return {};
}
ii::core::Result<void> RemakeExportModel::selectFormat(int index) {
    if (index<0 || index>1) return ii::core::fail(ii::core::ErrorCode::out_of_range,"Export format is unavailable");
    (void)formatIndex.set(index);selectionChanged();return {};
}
ii::core::Result<void> RemakeExportModel::review() {
    if (!canExport.get()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Select an available export first");
    (void)reviewing.set(true);return {};
}
void RemakeExportModel::backToSelection(){(void)reviewing.set(false);}
ii::core::Result<void> RemakeExportModel::requestExport() {
    if (!canExport.get()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Export is unavailable for this selection");
    std::vector<ArtboardExportSelection> selection;selection.reserve(selectionOrder_.size());
    for (const auto &id:selectionOrder_) {
        const auto row=std::ranges::find_if(rows.get(),[&](const auto &item){return item->id==id && item->included.get();});
        if (row==rows.get().end()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"A selected canvas is unavailable");
        selection.push_back({id,static_cast<iiSharedCanvas::FrameIndex>(std::llround((*row)->frameValue.get())-1)});
    }
    ArtboardExportOptions options;options.numberedFiles=true;
    options.format=formatIndex.get()==1?ArtboardExportFormat::mp4:ArtboardExportFormat::png;
    if (profileIndex.get()>0) options.outputExtent=profiles_[std::size_t(profileIndex.get())-1].extent;
    auto result=exporter_->exportFrames(std::move(selection),options);
    if (!result) (void)status.set(result.error().message);
    return result;
}
void RemakeExportModel::cancel(){if(cancel_)cancel_();}
void RemakeExportModel::sizeChanged(double w,double h,double padding){
    if(!std::isfinite(w)||!std::isfinite(h)||!std::isfinite(padding)||w<=0||h<=0||padding<0)return;
    (void)width.set(w);(void)height.set(h);(void)contentWidth.set(std::max(1.0,w-padding));
}
ii::core::Result<void> buildRemakeExport(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                         std::shared_ptr<RemakeExportModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Export view requires its model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeExportBackend>([model]{return NativeRemakeExportBackend(model);});
    return lvui_generated::NativeRemakeExport::build(builder,parent,[](auto &) {},nullptr,factories);
}
} // namespace dreamscapes::native
