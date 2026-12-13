#include "Dreamscapes/Native/NativeRemakeExport.h"
#include "iiGUI/WidgetState.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char *message){if(!ok)throw std::runtime_error(message);}
void good(ii::core::Result<void> r){if(!r)throw std::runtime_error(r.error().message);}
template<class T>T take(ii::core::Result<T> r){if(!r)throw std::runtime_error(r.error().message);return std::move(*r);}
}
int main(){
    using namespace dreamscapes::native;
    using namespace iiSharedCanvas;
    try {
        auto document=DocumentSession::create();Document source;source.extent={10,10};source.timeline={{24,1},2};
        source.artboards={Artboard{"a","Coast",{{0,0},{2,3}}},Artboard{"b","Story",{{4,0},{3,2}}}};
        good(document->attach(source,"Canvas.iisc"));
        ii::runtime::EventLoop loop;auto exporter=ArtboardExportService::create(document,loop,[](ii::runtime::Task){return true;});
        ii::gui::FileDialogCompletion picker;
        exporter->setPicker([&](auto options,auto done){check(options.mode==ii::gui::FileDialogMode::directory,"Wrong picker type");picker=std::move(done);return ii::core::Result<void>{};});
        const auto profiles=take(parseRemakeExportProfiles(R"JSON({"profiles":[
          {"id":"instagram","label":"Instagram","layout":"Square","width":1080,"height":1080,"format":"png"},
          {"id":"youtube","label":"YouTube","layout":"Widescreen","width":1920,"height":1080,"format":"mp4"},
          {"id":"pixiv","label":"Pixiv","layout":"Original","width":0,"height":0,"format":"png"}]})JSON"));
        check(!parseRemakeExportProfiles(R"({"profiles":[{"id":"bad","label":"Bad","layout":"Original","width":0,"height":2,"format":"png"}]})") &&
              !parseRemakeExportProfiles(R"({"profiles":[{"id":"bad","label":"Bad","layout":"Original","width":"0","height":0,"format":"png"}]})"),
              "invalid dimensions were accepted as original size");
        std::ifstream profileFile(std::string(DREAMSCAPES_TEST_RESOURCES)+"/design/remake/export-profiles.json");
        const std::string profileJson((std::istreambuf_iterator<char>(profileFile)),std::istreambuf_iterator<char>());
        const auto productProfiles=take(parseRemakeExportProfiles(profileJson));
        for (const auto id:{"x","facebook","instagram","threads","pinterest","pixiv","artstation","tumblr","mastodon","linkedin","youtube"})
            check(std::ranges::any_of(productProfiles,[&](const auto &profile){return profile.id==id;}),"a platform export choice is missing");
        int canceled=0;auto model=RemakeExportModel::create(document,exporter,[&]{++canceled;},profiles);
        check(model->rows.get().size()==2 && model->selectedCount.get()==0 && !model->canExport.get(),
              "Export should start with an explicit canvas selection");
        good(model->selectProfile(1));
        model->rows.get()[1]->setIncluded(true);model->rows.get()[1]->moveFrame(2);
        model->rows.get()[0]->setIncluded(true);model->rows.get()[0]->moveFrame(1);
        check(model->selectedCount.get()==2 && model->canExport.get() && model->outputLabel.get()=="1080 × 1080" &&
              model->rows.get()[1]->label.get().starts_with("01") && model->rows.get()[0]->label.get().starts_with("02") &&
              model->rows.get()[1]->frameLabel.get()=="Frame 2 / 2" && model->rows.get()[0]->frameLabel.get()=="Frame 1 / 2",
              "Canvas selection order, platform dimensions or independent frames were lost");
        good(model->selectFormat(1));check(!model->canExport.get(),"Unavailable video encoding was enabled");
        good(model->selectFormat(0));good(model->selectProfile(3));
        check(model->canExport.get() && model->outputLabel.get()=="Original size" && model->formatLabel.get()=="PNG",
              "An original-size platform choice invented an export extent");
        auto videoModel=RemakeExportModel::create(document,exporter,[]{},profiles,true);
        videoModel->rows.get()[1]->setIncluded(true);videoModel->rows.get()[0]->setIncluded(true);
        good(videoModel->selectProfile(1));good(videoModel->selectFormat(1));
        check(videoModel->canExport.get() && videoModel->formatLabel.get()=="MP4" &&
              videoModel->profileStatus.get().find("audio")!=std::string::npos &&
              !videoModel->rows.get()[0]->showFrame.get(),
              "Video selection did not allow multiple canvases or describe audio");
        good(model->review());
        check(model->reviewing.get() && model->filesLabel.get()=="2 PNG files",
              "Export review did not reflect the chosen files and sequence");
        model->backToSelection();check(!model->reviewing.get(),"Export review could not return to selection");
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto root=take(state->content_host({},"root",{328,700}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return buildRemakeExport(builder,{},model);}));
        (void)take(state->drawing_snapshot({328,700}));
        auto find=[&](std::string_view id){for(const auto &node:take(state->snapshots()))
            if(node.id==id || node.id.ends_with(std::string("/")+std::string(id)))return take(state->find(node.id));
            throw std::runtime_error("Missing export control "+std::string(id));};
        check(take(find("remakeExportTitle").snapshot()).text=="Export artboards", "Figma export panel is missing");
        (void)find("remakeExportProfile");
        (void)find("remakeExportFormat");
        const auto slider=take(find("remakeExportFrame").snapshot()).bounds;
        good(state->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=slider.x+slider.width*.95,
                           .y=slider.y+slider.height*.5,.buttons=1}));
        good(state->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=slider.x+slider.width*.95,
                           .y=slider.y+slider.height*.5}));
        check(model->rows.get()[0]->frameValue.get()==2 && model->rows.get()[1]->frameValue.get()==2,
              "The frame slider did not update only its canvas");
        model->rows.get()[0]->moveFrame(1);
        good(model->selectFormat(1));
        check(std::ranges::none_of(take(state->snapshots()),[](const auto &node) {
            return node.id=="remakeExportFrame" || node.id.ends_with("/remakeExportFrame");
        }),"Image frame sliders remained visible after choosing video");
        good(model->selectFormat(0));
        (void)take(state->drawing_snapshot({328,700}));
        check(take(find("remakeExportFrameLabel").snapshot()).text=="Frame 1 / 2",
              "Returning to image did not restore the chosen canvas frame");
        const auto controls=take(state->snapshots());
        check(std::ranges::any_of(controls,[](const auto &node) {
            return node.id.ends_with("/control") && node.accessibility_name=="Platform" && node.enabled;
        }),"the interactive output selector did not identify platform choice");
        good(find("remakeExportReview").activate());
        check(take(find("remakeExportTitle").snapshot()).text=="Review export" &&
              take(find("remakeExportFiles").snapshot()).text=="2 PNG files",
              "The review action did not mount the export review state");
        good(find("remakeExportBack").activate());
        good(find("remakeExportStart").activate());
        check(bool(picker) && exporter->busy.get(),"Export action did not request the destination");
        picker(ii::gui::FileDialogSelection{.canceled=true});
        check(!exporter->busy.get(),"Canceled export remained busy");
        model->rows.get()[0]->setIncluded(false);model->rows.get()[1]->setIncluded(false);
        check(!model->canExport.get() && !take(find("remakeExportStart").snapshot()).enabled,
              "Empty selection was allowed to export");
        good(document->attach(source,"Replacement.iisc"));
        check(model->rows.get().size()==2 && model->selectedCount.get()==0,
              "Replacing a document with the same canvas list lost its export choices");
        good(find("remakeExportCancel").activate());check(canceled==1,"Closing export did not reach its owner");
        state->close();exporter->close();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
