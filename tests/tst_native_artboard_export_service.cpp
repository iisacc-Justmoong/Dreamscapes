#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "Dreamscapes/Native/NativeArtboardExportService.h"
#include "Dreamscapes/Native/NativeRemakeExport.h"
#include <iiFileProvider>
#include <iiVisualCodec/ImageCodec.h>
#if DREAMSCAPES_VIDEO_EXPORT
#include <iiVisualCodec/VideoCodec.h>
#endif
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs=std::filesystem;
using namespace dreamscapes::native;
using namespace iiSharedCanvas;
namespace {
void check(bool ok,const char *message) {if (!ok) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
}
int main() {
    try {
        iiFileProvider::native::TemporaryDirectory root(fs::canonical(DREAMSCAPES_TEST_RESOURCES));
        check(root.isValid(),"Cannot create export fixtures");
        auto document=DocumentSession::create();
        Document source;source.extent={10,10};source.artboards={Artboard{"a","Coast",{{0,0},{2,3}},0xffffffffU,true},
            Artboard{"b","Story",{{4,0},{3,2}},0xff000000U,true}};
        good(document->attach(source,"Canvas.iisc"));
        ii::runtime::EventLoop loop;std::vector<ii::runtime::Task> jobs;
        auto service=ArtboardExportService::create(document,loop,[&](ii::runtime::Task job){jobs.push_back(std::move(job));return true;});
        ii::gui::FileDialogOptions options;ii::gui::FileDialogCompletion complete;
        service->setPicker([&](auto value,auto callback){options=std::move(value);complete=std::move(callback);return ii::core::Result<void>{};});
        auto run=[&] {check(jobs.size()==1,"Expected one export job");auto job=std::move(jobs.front());jobs.clear();job();(void)loop.poll();};
        {
            good(document->setReadOnly(true));
            check(!service->available.get() && !service->exportSelected({"a"}),
                  "view-only access allowed an export");
            good(document->setReadOnly(false));
            check(service->available.get(),"restoring access did not restore export availability");
            good(service->exportSelected({"a"}));
            good(document->setReadOnly(true));
            complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});
            check(!service->busy.get() && jobs.empty(),"a pending export dialog survived view-only access");
            good(document->setReadOnly(false));
            good(service->exportSelected({"a"}));
            complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});
            good(document->setReadOnly(true));run();
            check(!fs::exists(root.path()/"Coast.png"),"a queued export ran after access became view-only");
            good(document->setReadOnly(false));
        }
        check(service->available.get() && !service->exportSelected({}) && !service->exportSelected({"unknown"}),
              "Export accepted empty or unknown artboards");
        good(service->exportSelected({"a","b"}));
        check(service->busy.get() && jobs.empty() && options.mode==ii::gui::FileDialogMode::directory,
              "Export did not request a directory before starting work");
        Document replacement;replacement.extent={1,1};replacement.artboards={Artboard{"replacement","Other",{{0,0},{1,1}}}};
        good(document->attach(replacement,"Other.iisc"));
        complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});
        check(jobs.size()==1 && !fs::exists(root.path()/"Coast.png"),"Export ran on the UI thread");
        run();
        check(!service->busy.get() && service->written.get().size()==2 &&
              fs::exists(root.path()/"Coast.png") && fs::exists(root.path()/"Story.png"),
              "Export did not use the snapshot captured before the picker");
        const auto bytes=iiFileProvider::native::File::read(root.path()/"Coast.png");
        const auto decoded=ii::visual::image::decode(std::span(reinterpret_cast<const std::uint8_t *>(bytes.data()),bytes.size()));
        check(decoded && decoded->width==2 && decoded->height==3,"Exported PNG has the wrong artboard dimensions");
        good(document->attach(source,"Canvas.iisc"));
        const auto old=iiFileProvider::native::File::read(root.path()/"Coast.png");
        good(service->exportSelected({"a"}));complete(ii::gui::FileDialogSelection{.paths={root.path().string()}});run();
        check(service->written.get().empty() && !service->status.get().empty() &&
              iiFileProvider::native::File::read(root.path()/"Coast.png")==old,"An existing export was overwritten");
        const auto partial=root.path()/"partial";iiFileProvider::native::File::createDirectories(partial);
        iiFileProvider::native::File::create(partial/"Story.png","existing");
        good(service->exportSelected({"a","b"}));complete(ii::gui::FileDialogSelection{.paths={partial.string()}});run();
        check(service->written.get().size()==1 && fs::exists(partial/"Coast.png") &&
              iiFileProvider::native::File::read(partial/"Story.png")=="existing" &&
              service->status.get().find("1")!=std::string::npos,
              "A partial export hid its output or overwrote an existing file");
        const auto profile=root.path()/"profile";iiFileProvider::native::File::createDirectories(profile);
        ArtboardExportOptions output;output.outputExtent=CanvasExtent{4,4};output.numberedFiles=true;
        good(service->exportSelected({"a"},output));complete(ii::gui::FileDialogSelection{.paths={profile.string()}});run();
        const auto profileBytes=iiFileProvider::native::File::read(profile/"01-Coast.png");
        const auto profileImage=ii::visual::image::decode(std::span(reinterpret_cast<const std::uint8_t *>(profileBytes.data()),profileBytes.size()));
        check(profileImage && profileImage->width==4 && profileImage->height==4 && profileImage->rgba[15]==0,
              "Export options were not delivered through the worker to the published file");
        const auto choices=parseRemakeExportProfiles(R"({"profiles":[
            {"id":"instagram","label":"Instagram","layout":"Square","width":4,"height":4,"format":"png"},
            {"id":"pixiv","label":"Pixiv","layout":"Original","width":0,"height":0,"format":"png"}]})");
        check(bool(choices),"platform profile fixture was rejected");
        auto panel=RemakeExportModel::create(document,service,[]{},*choices);
        panel->rows.get()[1]->setIncluded(false);
        const auto selectedProfile=root.path()/"selected-platform";iiFileProvider::native::File::createDirectories(selectedProfile);
        good(panel->selectProfile(1));good(panel->requestExport());
        complete(ii::gui::FileDialogSelection{.paths={selectedProfile.string()}});run();
        const auto selectedBytes=iiFileProvider::native::File::read(selectedProfile/"Coast.png");
        const auto selectedImage=ii::visual::image::decode(std::span(reinterpret_cast<const std::uint8_t *>(selectedBytes.data()),selectedBytes.size()));
        check(selectedImage && selectedImage->width==4 && selectedImage->height==4,
              "selected platform did not reach the actual exported image");
        const auto originalProfile=root.path()/"original-platform";iiFileProvider::native::File::createDirectories(originalProfile);
        good(panel->selectProfile(2));good(panel->requestExport());
        complete(ii::gui::FileDialogSelection{.paths={originalProfile.string()}});run();
        const auto originalBytes=iiFileProvider::native::File::read(originalProfile/"Coast.png");
        const auto originalImage=ii::visual::image::decode(std::span(reinterpret_cast<const std::uint8_t *>(originalBytes.data()),originalBytes.size()));
        check(originalImage && originalImage->width==2 && originalImage->height==3,
              "original-size platform selection changed the artboard dimensions");
#if DREAMSCAPES_VIDEO_EXPORT
        const auto video=root.path()/"video";iiFileProvider::native::File::createDirectories(video);
        ArtboardExportOptions movie;movie.format=ArtboardExportFormat::mp4;movie.outputExtent=CanvasExtent{16,16};
        good(service->exportSelected({"a"},movie));complete(ii::gui::FileDialogSelection{.paths={video.string()}});run();
        const auto videoBytes=iiFileProvider::native::File::read(video/"Coast.mp4");
        const auto movieResult=ii::visual::video::decode(std::span(reinterpret_cast<const std::uint8_t *>(videoBytes.data()),videoBytes.size()));
        check(movieResult && movieResult->frames.size()==1 && movieResult->info.width==16 &&
              service->written.get().size()==1,"The worker did not publish the encoded MP4");
#endif
        good(service->exportSelected({"a"}));complete(ii::gui::FileDialogSelection{.canceled=true});
        check(!service->busy.get() && jobs.empty(),"Canceling the picker started an export");
        const auto closed=root.path()/"closed";iiFileProvider::native::File::createDirectories(closed);
        good(service->exportSelected({"a"}));complete(ii::gui::FileDialogSelection{.paths={closed.string()}});
        service->close();run();
        check(!fs::exists(closed/"Coast.png"),"A closed exporter published queued work");
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
}
