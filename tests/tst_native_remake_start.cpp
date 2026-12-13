#include "Dreamscapes/Native/NativeRemakeStart.h"
#include "Dreamscapes/Native/NativeApplicationShellView.h"
#include "Dreamscapes/Native/NativeApplicationCommand.h"
#include "Dreamscapes/Views/Home/NativeCanvasWorkspace.h"
#include "iiGUI/WidgetState.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <source_location>

namespace {
void check(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
void good(ii::core::Result<void> result, const char *context="operation",
          const std::source_location where=std::source_location::current()) {
    if (!result) throw std::runtime_error(std::string(context)+" at line "+std::to_string(where.line())+": "+result.error().message);
}
template<class T> T take(ii::core::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
}

int main(int argc, char **argv) {
    using namespace dreamscapes::native;
    try {
        check(argc==3,"Figma icon and existing queue icon paths are required");
        const std::string_view command[]{"--list-remake-views"};
        const auto catalog=applicationCommand(command);
        check(catalog && catalog->code==0 && catalog->text.find("1831:4229")!=std::string::npos &&
              catalog->text.find("823:87253")!=std::string::npos &&
              catalog->text.find("1878:3790")==std::string::npos,
              "Agent command did not reflect the current Figma design inventory");
        std::ifstream file(argv[1],std::ios::binary);
        std::string icon{std::istreambuf_iterator<char>(file),{}};
        check(!icon.empty(),"Figma icon is missing");
        int opens=0, creates=0;
        auto model=std::make_shared<RemakeStartModel>([&](RemakeStartAction action) -> ii::core::Result<void> {
            if (action==RemakeStartAction::openDocument) {
                ++opens;
                return ii::core::fail(ii::core::ErrorCode::unsupported,"Open unavailable");
            }
            ++creates; return {};
        });
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto root=take(state->content_host({},"root",{1440,868}));
        good(root.set_content([&](ii::gui::WidgetBuilder &builder){return buildRemakeStart(builder,{},model,icon);}));
        const auto drawing=take(state->drawing_snapshot({1440,868}));
        auto imageCount=drawing.images.size();
        for (const auto &layer:drawing.overlays) imageCount+=layer.images.size();
        for (const auto &scene:drawing.scenes) for (const auto &layer:scene.layers) imageCount+=layer.images.size();
        const auto iconBounds=take(take(root.content_item("remakeEmptyCanvasIcon")).snapshot()).bounds;
        check(imageCount>0 && iconBounds.width==18 && iconBounds.height==18,
              "Figma canvas icon was not rendered at its intrinsic size");
        auto open=take(root.content_item("remakeOpenDocument"));
        auto create=take(root.content_item("remakeNewDocument"));
        check(take(open.snapshot()).text=="Open .iisc", "Figma open action missing");
        check(take(create.snapshot()).text=="New .iisc", "Figma new action missing");
        good(open.activate());
        check(opens==1 && model->status.get()=="Open unavailable", "Open failure was not presented");
        good(create.activate());
        check(creates==1 && model->status.get().empty(), "New action did not reach its injected handler");
        state->close();

        std::ifstream queueFile(argv[2],std::ios::binary);
        std::string queueIcon{std::istreambuf_iterator<char>(queueFile),{}};
        check(!queueIcon.empty(),"Existing Home queue icon is missing");
        auto shell=NativeApplicationShell::create(queueIcon);
        ii::runtime::EventLoop loop;
        ii::gui::FileDialogCompletion pickedExport;
        good(shell->connectCanvasFiles(loop,[](ii::runtime::Task){return true;}));
        shell->setCanvasFilePicker([&](ii::gui::FileDialogOptions options,ii::gui::FileDialogCompletion done) {
            check(options.mode==ii::gui::FileDialogMode::directory,"Export used the wrong destination picker");
            pickedExport=std::move(done);return ii::core::Result<void>{};
        });
        auto tree=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        good(tree->construct([&](ii::gui::WidgetBuilder &builder){return buildNativeRemakeApplicationShell(builder,{},shell);}));
        good(tree->activate_paint_view());
        good(shell->setViewport({1440,900}));
        (void)take(tree->drawing_snapshot({1440,900}));
        ii::gui::Widget newDocument;
        for (const auto &node:take(tree->snapshots()))
            if (node.id.ends_with("/remakeNewDocument")) newDocument=take(tree->find(node.id));
        check(!newDocument.is_null(),"Remake shell did not mount the document entry view");
        good(newDocument.activate());
        check(!shell->atHome.get() && bool(shell->canvasWorkspace()),"New document did not open the existing canvas setup");
        auto setup=shell->canvasWorkspace();
        good(setup->customSize());
        good(setup->edit("draftWidth","80")); good(setup->edit("draftHeight","60"));
        good(setup->createCanvas());
        auto createdDocument=shell->documentSession()->snapshot();
        check(createdDocument && createdDocument->artboards.size()==1 &&
              createdDocument->artboards.front().region.origin.x==0 &&
              createdDocument->artboards.front().region.origin.y==0 &&
              createdDocument->artboards.front().region.extent.width==80 &&
              createdDocument->artboards.front().region.extent.height==60 &&
              shell->documentSession()->dirty.get(),"A new document must start with its first artboard");
        iiSharedCanvas::Document document; document.extent={100,100};
        document.artboards={iiSharedCanvas::Artboard{"first","Coast",{{0,0},{50,40}}},
                            iiSharedCanvas::Artboard{"second","Story",{{60,0},{30,60}}}};
        good(shell->documentSession()->attach(std::move(document),"Example.iisc"));
        good(shell->navigate("editor"));
        (void)take(tree->drawing_snapshot({1440,900}));
        ii::gui::Widget artboardList;
        for (const auto &node:take(tree->snapshots()))
            if (node.id.ends_with("/remakeArtboards")) artboardList=take(tree->find(node.id));
        if (artboardList.is_null()) {
            std::string detail="Remake editor did not mount the artboard navigator";
            for (const auto &node:take(tree->snapshots()))
                if (node.id.find("remake")!=std::string::npos)
                    detail+="; "+node.id+" "+std::to_string(node.bounds.width)+"x"+std::to_string(node.bounds.height);
            throw std::runtime_error(detail);
        }
        (void)take(artboardList.snapshot());
        auto second=take(artboardList.keyed_content_item("second","remakeArtboardRow"));
        const auto bounds=take(second.snapshot()).bounds;
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=bounds.x+10,.y=bounds.y+10,.buttons=1}));
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=bounds.x+10,.y=bounds.y+10}));
        check(shell->documentSession()->selectedArtboard.get()=="second",
              "Remake navigator did not select the document artboard");
        auto find=[&](std::string_view id) {
            for (const auto &node:take(tree->snapshots()))
                if (node.id==id || node.id.ends_with(std::string("/")+std::string(id))) return take(tree->find(node.id));
            throw std::runtime_error("Missing widget "+std::string(id));
        };
        auto addArtboard=find("remakeAddArtboard");
        check(take(addArtboard.snapshot()).enabled,"Remake shell did not expose artboard creation");
        good(addArtboard.activate(), "open artboard presets");
        (void)take(tree->drawing_snapshot({1440,900}));
        check(take(find("remakePresetTitle").snapshot()).text=="Add artboard", "Artboard preset panel did not open");
        good(find("remakePresetCustom").activate(), "select custom size");
        auto edit=[&](std::string_view id,std::string value) {
            good(find(id).focus(), "focus dimension");
            good(tree->input({.kind=ii::gui::WidgetInputKind::key_down,.key=ii::gui::WidgetKey::select_all}), "select dimension");
            good(tree->input({.kind=ii::gui::WidgetInputKind::text,.text=std::move(value)}), "edit dimension");
        };
        edit("remakePresetWidth","80"); edit("remakePresetHeight","60");
        const auto prior=shell->documentSession()->snapshot();
        good(find("remakePresetAdd").activate(), "add artboard");
        const auto updated=shell->documentSession()->snapshot();
        check(updated->artboards.size()==3 && prior->artboards.size()==2 &&
              updated->artboards.back().region.extent.width==80 &&
              updated->artboards.back().region.extent.height==60 &&
              shell->documentSession()->selectedArtboard.get()==updated->artboards.back().id &&
              shell->documentSession()->dirty.get(),"Adding an artboard did not preserve and update the document");
        good(shell->setViewport({390,844}));
        (void)take(tree->drawing_snapshot({390,844}));
        ii::gui::Widget compactCoast;
        for (const auto &node:take(tree->snapshots()))
            if (node.id.ends_with("/remakeCompactArtboard") && node.text=="Coast") compactCoast=take(tree->find(node.id));
        check(!compactCoast.is_null(),"Compact document did not expose its artboards");
        good(compactCoast.activate(), "select compact artboard");
        check(shell->documentSession()->selectedArtboard.get()=="first", "Compact selection did not update the document session");
        check(take(find("remakeCompactAddArtboard").snapshot()).enabled,"Compact artboard creation is unavailable");
        good(find("remakeCompactAddArtboard").activate(), "open compact artboard presets");
        (void)take(tree->drawing_snapshot({390,844}));
        check(take(find("remakePresetTitle").snapshot()).text=="Add artboard", "Compact artboard presets did not open");
        good(find("remakePresetCancel").activate());
        good(shell->setViewport({1440,900}));
        (void)take(tree->drawing_snapshot({1440,900}));
        check(shell->documentSession()->selectedArtboard.get()=="first", "Resizing changed the selected artboard");
        check(take(find("remakeDocumentExport").snapshot()).enabled,"Document export action was not connected");
        good(find("remakeDocumentExport").activate(),"open document export");
        (void)take(tree->drawing_snapshot({1440,900}));
        check(take(find("remakeExportTitle").snapshot()).text=="Export artboards", "Document export panel did not open");
        const auto choice=take(find("remakeExportInclude").snapshot()).bounds;
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_down,.x=choice.x+8,.y=choice.y+8,.buttons=1}),"select export canvas");
        good(tree->input({.kind=ii::gui::WidgetInputKind::pointer_up,.x=choice.x+8,.y=choice.y+8}),"finish export selection");
        good(find("remakeExportStart").activate(),"choose export destination");
        check(bool(pickedExport),"Document export did not open the injected folder picker");
        pickedExport(ii::gui::FileDialogSelection{.canceled=true});
        good(find("remakeExportCancel").activate(),"close document export");
        tree->close();shell->disconnectCanvasFiles();
    } catch (const std::exception &error) {std::cerr<<error.what()<<'\n'; return 1;}
}
