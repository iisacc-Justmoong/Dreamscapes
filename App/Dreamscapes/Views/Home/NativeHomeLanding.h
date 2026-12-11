#pragma once

#include "NativeHomeRecentFiles.h"
#include "NativeHomeRecentGenerations.h"
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dreamscapes::home {
// Immutable card data and its stable source token. The shell owns the source
// models and resolves tokens when an action is invoked, including after refresh.
struct HomeLandingCard final {
    std::string token, name, preview, detail;
    bool operator==(const HomeLandingCard &) const = default;
};

// Owner-thread presentation of the home page. Input snapshots and commands are
// explicitly supplied by the shell; this model does not access storage itself.
class HomeLandingModel final : public std::enable_shared_from_this<HomeLandingModel> {
  public:
    struct Actions final {
        std::function<void(std::string)> openGeneration, openFile;
        std::function<void()> browseGenerations, browseFiles;
        std::function<void(const vm::Value &)> useSettings;
    };
    // The caller owns the external services; callbacks must remain valid for
    // this model's lifetime or capture those services weakly.
    explicit HomeLandingModel(Actions actions = {});
    // Rows and entries are aligned, newest-first snapshots. The first item is
    // featured, remaining items populate the recent row, and an empty snapshot
    // retires the old feature and its actions without fabricating metadata.
    void setHistory(const std::vector<RecentGenerationRow> &, const std::vector<vm::Value> &,
                    std::string emptyMessage, bool canUseSettings);
    // Replace the file projection with the provider's ordered snapshot; no
    // filesystem access or selection mutation is performed by this method.
    void setFiles(const std::vector<RecentFileRow> &, std::string emptyMessage);
    // Accept the content width and LVUI metrics supplied by the view. Invalid
    // input preserves the prior geometry; resizing does not access user data.
    void resize(double width, double cardGap, double heroInset, double heroGap);
    // Dispatch the feature's current stable token if the snapshot still has it.
    void openLatest();
    // Dispatch the captured recipe only when its owner declared it restorable.
    void useLatestSettings();
    // Both card actions revalidate the token against the latest snapshot before
    // invoking the supplied handler, so obsolete cards cannot open stale data.
    void openGeneration(const std::string &token);
    void openFile(const std::string &token);
    // Browse commands delegate navigation to the owner and do not mutate data.
    void browseGenerations();
    void browseFiles();
    ii::core::Observable<bool> hasLatest{false}, hasPrompt{false}, hasMetadata{false},
        hasModel{false}, hasResolution{false}, hasAspectRatio{false}, hasSeed{false}, hasModified{false},
        showGenerationsEmpty{true}, showFilesEmpty{true}, canUseSettings{false}, heroWide{true};
    ii::core::Observable<std::string> latestName, latestPreview, latestPrompt, latestMetadata,
        latestStatus, latestModel, latestResolution, latestAspectRatio, latestSeed, latestModified,
        generationsEmpty{"No generated images yet"}, filesEmpty{"No recent files"};
    ii::core::Observable<double> cardWidth{200}, cardHeight{220}, heroImageWidth{400}, heroHeight{280};
    ii::core::Observable<std::vector<HomeLandingCard>> generations, files;
  private:
    // Publish bounded card snapshots after data or geometry changes; the full
    // lists remain available for stale-token checks until the next replacement.
    void publishCards();
    Actions actions_;
    std::vector<HomeLandingCard> allGenerations_, allFiles_;
    std::string latestToken_;
    vm::Value latestRecipe_;
    std::size_t visibleCount_ = 4;
};
}
