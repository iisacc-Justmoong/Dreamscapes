#include "Dreamscapes/Native/NativeApplicationShellView.h"
#include "iiGUI/WidgetState.h"
#include <iiGUI>
#include <fstream>
#include <cmath>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

using namespace dreamscapes;
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) {if(value.error().cause) std::rethrow_exception(value.error().cause);throw std::runtime_error(value.error().message);}}
template<class T> T take(ii::core::Result<T> value) {if (!value) {if(value.error().cause) std::rethrow_exception(value.error().cause);throw std::runtime_error(value.error().message);}return std::move(*value);}
int main(int argc,char **argv) {
    try {
        check(argc==2,"queue asset path missing");
        std::ifstream asset(argv[1],std::ios::binary); std::string svg{std::istreambuf_iterator<char>(asset),{}};
        auto shell=native::NativeApplicationShell::create(svg);
        std::vector<home::RecentGenerationRow> generations;
        std::vector<home::RecentFileRow> files;
        std::vector<vm::Value> entries;
        for (int i=0;i<5;++i) {
            auto n=std::to_string(i);
            generations.push_back({"g"+n,"g"+n,"generation "+n,{},{},{},false});
            entries.emplace_back(vm::Object{{"prompt",vm::Value("saved prompt")},{"modelName",vm::Value("Model A")},
                {"width",vm::Value(1536)},{"height",vm::Value(1024)},
                {"seed",vm::Value(42)},{"dateText",vm::Value("2026-12-11")}});
            files.push_back({"f"+n,"f"+n,"file "+n,{},{},{},{},{},false});
        }
        shell->homeLanding()->setHistory(generations,entries,"none",false);
        shell->homeLanding()->setFiles(files,"none");
        ii::runtime::EventLoop loop; ii::gui::detail::WidgetFrameHooks hooks;
        hooks.events=[&]() -> ii::core::Result<ii::runtime::EventLoop *> {return &loop;};
        auto tree=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();},ii::gui::WidgetAppearance{},hooks);
        good(tree->construct([&](ii::gui::WidgetBuilder &builder){return native::buildNativeDreamscapesShell(builder,{},shell);}));
        good(tree->activate_paint_view()); good(shell->setViewport({1400,850}));
        (void)take(tree->drawing_snapshot({1400,850}));
        auto snapshots=take(tree->snapshots());
        auto bounds=[&](std::string_view id) {
            for (const auto &node:snapshots) if (node.id.ends_with(id)) return node.bounds;
            throw std::runtime_error("missing landing widget: "+std::string(id));
        };
        auto title=bounds("titleBarDrag"); auto composer=bounds("landingComposer");
        auto latestHeader=bounds("landingLatestHeader"); auto panel=bounds("landingLatestWide");
        auto hero=bounds("landingLatestImage"); auto generated=bounds("landingGenerationsSection"); auto recent=bounds("landingFilesSection");
        check(title.height>0 && composer.y<latestHeader.y && latestHeader.y<panel.y &&
              panel.y<=hero.y && hero.y<generated.y && generated.y<recent.y,
              "shipping shell did not retain the title bar or vertically stack home sections");
        check(hero.x>panel.x && hero.y>panel.y && bounds("landingLatestName").x>hero.x+hero.width &&
              bounds("landingLatestModel").height>0 && bounds("landingLatestResolution").height>0 &&
              bounds("landingLatestAspectRatio").height>0 && bounds("landingLatestSeed").height>0 &&
              bounds("landingLatestModified").height>0,
              "featured result did not present padded artwork and separate metadata fields");
        for (const auto &node:snapshots) check(!node.id.ends_with("landingHeader"),"unrequested workspace header is still visible");
        std::vector<ii::gui::Rect> cards;
        for (const auto &node:snapshots) if (node.id.ends_with("landingGenerationCard")) cards.push_back(node.bounds);
        check(cards.size()==4 && cards[1].x>cards[0].x && std::abs(cards[1].y-cards[0].y)<1,
              "recent generation cards were not arranged in a horizontal row");
        for (const auto &node:snapshots) {
            if (node.id.ends_with("landingAllLatest")) {
                good(take(tree->find(node.id)).activate());
                break;
            }
        }
        check(!shell->atHome.get(),"latest generation View all did not open history");
        good(shell->navigate("home"));
        good(shell->setViewport({600,750})); (void)take(tree->drawing_snapshot({600,750}));
        snapshots=take(tree->snapshots());
        check(bounds("landingLatestNarrow").width>0,"narrow home did not stack the featured result");
        std::string scrollId;
        for (const auto &node:snapshots) if (node.id.ends_with("landingScroll")) scrollId=node.id;
        check(!scrollId.empty(),"home scroll view is missing");
        auto scroll=take(tree->find(scrollId));
        good(scroll.set_scroll_offset(300));
        check(take(scroll.snapshot()).scroll_offset>0,"home content could not scroll vertically");
        shell->homeLanding()->setHistory({}, {}, "No generation history", false);
        (void)take(tree->drawing_snapshot({600,750})); snapshots=take(tree->snapshots());
        check(bounds("landingLatestEmpty").height>0,"empty history did not replace the featured result");
        for (const auto &node:snapshots) check(!node.id.ends_with("landingLatestSeed"),"stale metadata remained visible");
        iiSharedCanvas::Document document;document.extent={16,16};
        good(shell->documentSession()->attach(document,"fixture.iisc"));
        // This headless host has no display-frame source for modal animation.
        shell->generationFailure()->motionEnabled.set(false);
        good(shell->navigate("review"));good(shell->setViewport({1400,850}));
        (void)take(tree->drawing_snapshot({1400,850}));snapshots=take(tree->snapshots());
        check(bounds("generationReviewWorkspace").height>0 && bounds("homeComposerPanel").height>0,
              "shipping shell with an open document did not mount the generation progress view");
        tree->close();
    } catch (const std::exception &error) {std::cerr << error.what() << '\n'; return 1;}
}
