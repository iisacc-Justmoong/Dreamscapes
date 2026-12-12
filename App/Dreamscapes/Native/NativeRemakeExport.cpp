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
void RemakeExportRow::setIncluded(bool value) {
    if (included.get()==value) return;
    (void)included.set(value);
    if (auto model=owner.lock()) model->selectionChanged();
}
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
    (void)profileNames.set(std::move(names));
    const std::weak_ptr<RemakeExportModel> weak=shared_from_this();
    boardsObserver_=document_->artboards.observe([weak](const auto &boards,std::uint64_t){if(auto value=weak.lock())value->updateRows(boards);},true);
    busyObserver_=exporter_->busy.observe([weak](bool,std::uint64_t){if(auto value=weak.lock())value->selectionChanged();});
    availableObserver_=exporter_->available.observe([weak](bool,std::uint64_t){if(auto value=weak.lock())value->selectionChanged();});
    statusObserver_=exporter_->status.observe([weak](const auto &message,std::uint64_t){if(auto value=weak.lock())(void)value->status.set(message);},true);
    selectionChanged();
}
void RemakeExportModel::updateRows(const std::vector<DocumentArtboardRow> &boards) {
    const auto previous=rows.get();std::vector<std::shared_ptr<RemakeExportRow>> result;result.reserve(boards.size());
    for (const auto &board:boards) {
        auto row=std::make_shared<RemakeExportRow>();row->id=board.token;row->name=board.name;row->dimensions=board.dimensions;row->owner=shared_from_this();
        const auto found=std::ranges::find_if(previous,[&](const auto &item){return item->id==board.token;});
        if (found!=previous.end()) (void)row->included.set((*found)->included.get());
        result.push_back(std::move(row));
    }
    (void)rows.set(std::move(result));selectionChanged();
}
void RemakeExportModel::selectionChanged() {
    const auto count=static_cast<std::size_t>(std::ranges::count_if(rows.get(),[](const auto &row){return row->included.get();}));
    (void)selectedCount.set(count);(void)selectionLabel.set(std::to_string(count)+(count==1?" artboard":" artboards"));
    (void)filesLabel.set(std::to_string(count)+" "+formatLabel.get()+(count==1?" file":" files"));
    const auto index=profileIndex.get();
    const auto *profile=index>0 && std::size_t(index)<=profiles_.size()?&profiles_[std::size_t(index)-1]:nullptr;
    std::string explanation;
    if (profile && profile->format=="mp4" && !videoAvailable_) explanation="Video export is not available";
    else if (profile && count!=1) explanation="Select one artboard for this profile";
    else if (profile && profile->format=="mp4") explanation="Video export does not include audio";
    (void)profileStatus.set(std::move(explanation));
    (void)canExport.set(count>0 && (!profile || (count==1 && (profile->format=="png" || videoAvailable_))) &&
                        exporter_->available.get() && !exporter_->busy.get());
}
ii::core::Result<void> RemakeExportModel::selectProfile(int index) {
    if (index<0 || std::size_t(index)>profiles_.size())
        return ii::core::fail(ii::core::ErrorCode::out_of_range,"Export profile is unavailable");
    (void)profileIndex.set(index);
    const auto *profile=index?&profiles_[std::size_t(index)-1]:nullptr;
    (void)outputLabel.set(profile && profile->extent?std::to_string(profile->extent->width)+" × "+std::to_string(profile->extent->height):"Original size");
    (void)formatLabel.set(profile && profile->format=="mp4"?"MP4":"PNG");
    (void)layoutLabel.set(profile?profile->layout:std::string{});
    selectionChanged();return {};
}
ii::core::Result<void> RemakeExportModel::review() {
    if (!canExport.get()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Select an available export first");
    (void)reviewing.set(true);return {};
}
void RemakeExportModel::backToSelection(){(void)reviewing.set(false);}
void RemakeExportModel::setNumbered(bool value){(void)numbered.set(value);}
ii::core::Result<void> RemakeExportModel::requestExport() {
    if (!canExport.get()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Export is unavailable for this selection");
    std::vector<std::string> ids;
    for (const auto &row:rows.get()) if (row->included.get()) ids.push_back(row->id);
    ArtboardExportOptions options;
    options.numberedFiles=numbered.get();
    if (profileIndex.get()>0) {
        const auto &profile=profiles_[std::size_t(profileIndex.get())-1];options.outputExtent=profile.extent;
        if (profile.format=="mp4") options.format=ArtboardExportFormat::mp4;
    }
    auto result=exporter_->exportSelected(std::move(ids),options);
    if (!result) (void)status.set(result.error().message);
    return result;
}
void RemakeExportModel::cancel(){if(cancel_)cancel_();}
void RemakeExportModel::sizeChanged(double w,double h){
    if(!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0)return;
    (void)width.set(w);(void)height.set(h);
}
ii::core::Result<void> buildRemakeExport(ii::gui::WidgetBuilder &builder,ii::gui::Widget parent,
                                         std::shared_ptr<RemakeExportModel> model) {
    if (!model) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Export view requires its model");
    auto factories=lvui::native::BackendFactories{}.with<NativeRemakeExportBackend>([model]{return NativeRemakeExportBackend(model);});
    return lvui_generated::NativeRemakeExport::build(builder,parent,[](auto &) {},nullptr,factories);
}
} // namespace dreamscapes::native
