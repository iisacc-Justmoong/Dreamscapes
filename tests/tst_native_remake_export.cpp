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
        auto document=DocumentSession::create();Document source;source.extent={10,10};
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
        check(model->rows.get().size()==2 && model->selectedCount.get()==2 && model->canExport.get(),"Export selection did not start from the document");
        good(model->selectProfile(1));
        check(!model->canExport.get(),"A profile accepted multiple artboards");
        model->rows.get()[1]->setIncluded(false);
        check(model->selectedCount.get()==1 && model->canExport.get() && model->outputLabel.get()=="1080 × 1080",
              "Profile selection did not use its design dimensions");
        good(model->selectProfile(2));check(!model->canExport.get(),"Unsupported MP4 profile was enabled");
        good(model->selectProfile(3));
        check(model->canExport.get() && model->outputLabel.get()=="Original size" && model->formatLabel.get()=="PNG",
              "an original-size platform choice invented an export extent");
        auto videoModel=RemakeExportModel::create(document,exporter,[]{},profiles,true);
        videoModel->rows.get()[1]->setIncluded(false);good(videoModel->selectProfile(2));
        check(videoModel->canExport.get() && videoModel->formatLabel.get()=="MP4" &&
              videoModel->profileStatus.get().find("audio")!=std::string::npos,
              "An available MP4 profile was not exposed with its audio limitation");
        good(model->selectProfile(0));
        model->setNumbered(true);good(model->review());
        check(model->reviewing.get() && model->filesLabel.get()=="1 PNG file" && model->numbered.get(),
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
        const auto controls=take(state->snapshots());
        check(std::ranges::any_of(controls,[](const auto &node) {
            return node.id.ends_with("/control") && node.accessibility_name=="Platform" && node.enabled;
        }),"the interactive output selector did not identify platform choice");
        good(find("remakeExportReview").activate());
        check(take(find("remakeExportTitle").snapshot()).text=="Review export" &&
              take(find("remakeExportFiles").snapshot()).text=="1 PNG file",
              "The review action did not mount the export review state");
        good(find("remakeExportBack").activate());
        good(find("remakeExportStart").activate());
        check(bool(picker) && exporter->busy.get(),"Export action did not request the destination");
        picker(ii::gui::FileDialogSelection{.canceled=true});
        check(!exporter->busy.get(),"Canceled export remained busy");
        model->rows.get()[0]->setIncluded(false);
        check(!model->canExport.get() && !take(find("remakeExportStart").snapshot()).enabled,
              "Empty selection was allowed to export");
        good(find("remakeExportCancel").activate());check(canceled==1,"Closing export did not reach its owner");
        state->close();exporter->close();
    }catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
}
