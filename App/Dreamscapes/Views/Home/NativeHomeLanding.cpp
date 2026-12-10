#include "NativeHomeLanding.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dreamscapes::home {
HomeLandingModel::HomeLandingModel(Actions actions) : actions_(std::move(actions)) {}

void HomeLandingModel::setHistory(const std::vector<RecentGenerationRow> &rows,
        const std::vector<vm::Value> &entries, std::string emptyMessage, bool canRestore) {
    latestToken_.clear(); latestRecipe_ = {}; allGenerations_.clear();
    std::string name, preview, prompt, metadata;
    if (!rows.empty() && !entries.empty()) {
        const auto &entry = entries.front();
        latestToken_ = rows.front().token;
        latestRecipe_ = vm::get(entry, "generationRecipe");
        name = rows.front().name; preview = rows.front().preview;
        prompt = vm::text(vm::get(entry, "prompt"));
        const auto model = vm::text(vm::get(entry, "modelName"));
        const auto width = vm::number(vm::get(entry, "width"));
        const auto height = vm::number(vm::get(entry, "height"));
        const auto seed = vm::number(vm::get(entry, "seed"),-1);
        const auto date = vm::text(vm::get(entry, "dateText"));
        auto append = [&](std::string value) { if (!value.empty()) { if (!metadata.empty()) metadata += "  ·  "; metadata += value; } };
        append(model);
        if (width > 0 && height > 0 && width <= 65536 && height <= 65536)
            append(std::to_string(int(width)) + " × " + std::to_string(int(height)));
        if (std::isfinite(seed) && seed>=0 && seed<=4294967295.0 && std::floor(seed)==seed)
            append("Seed " + std::to_string(static_cast<std::uint64_t>(seed)));
        append(date);
        for (std::size_t index = 1; index < rows.size(); ++index)
            allGenerations_.push_back({rows[index].token, rows[index].name, rows[index].preview, rows[index].summary});
    }
    (void)latestName.set(std::move(name)); (void)latestPreview.set(std::move(preview));
    (void)hasPrompt.set(!prompt.empty()); (void)latestPrompt.set(std::move(prompt));
    (void)hasMetadata.set(!metadata.empty()); (void)latestMetadata.set(std::move(metadata));
    (void)hasLatest.set(!latestToken_.empty());
    (void)canUseSettings.set(!latestToken_.empty() && canRestore);
    if (rows.size()==1) emptyMessage="No other recent generations";
    (void)generationsEmpty.set(std::move(emptyMessage));
    publishCards();
}
void HomeLandingModel::setFiles(const std::vector<RecentFileRow> &rows, std::string emptyMessage) {
    allFiles_.clear();
    for (const auto &row : rows) allFiles_.push_back({row.token,row.name,row.preview,row.date.empty()?row.description:row.date});
    (void)filesEmpty.set(std::move(emptyMessage));
    publishCards();
}
void HomeLandingModel::resize(double width, double gap) {
    if (!std::isfinite(width) || width < 0 || width > 8192 || !std::isfinite(gap) || gap < 0 || gap > 1024) return;
    constexpr double minimum=190;
    visibleCount_ = std::clamp<std::size_t>(static_cast<std::size_t>(std::floor((width+gap)/(minimum+gap))),1,4);
    const auto available = std::max(1.0, width - gap * double(visibleCount_-1));
    const auto card = available / double(visibleCount_);
    (void)cardWidth.set(card); (void)cardHeight.set(std::clamp(card*0.92,190.0,300.0));
    const bool wide = width >= 650;
    (void)heroWide.set(wide);
    (void)heroImageWidth.set(wide ? std::max(1.0,(width-gap)*0.56) : std::max(1.0,width));
    (void)heroHeight.set(wide ? std::clamp(width*0.26,220.0,320.0) : std::clamp(width*0.56,180.0,280.0));
    publishCards();
}
void HomeLandingModel::publishCards() {
    auto limit = [this](const auto &source) {
        return std::vector<HomeLandingCard>(source.begin(),source.begin()+std::min(source.size(),visibleCount_));
    };
    (void)generations.set(limit(allGenerations_)); (void)files.set(limit(allFiles_));
    (void)showGenerationsEmpty.set(allGenerations_.empty()); (void)showFilesEmpty.set(allFiles_.empty());
}
void HomeLandingModel::openLatest() { if (!latestToken_.empty() && actions_.openGeneration) actions_.openGeneration(latestToken_); }
void HomeLandingModel::useLatestSettings() { if (canUseSettings.get() && actions_.useSettings) actions_.useSettings(latestRecipe_); }
void HomeLandingModel::openGeneration(const std::string &token) {
    if (std::ranges::any_of(allGenerations_,[&](const auto &item){return item.token==token;}) && actions_.openGeneration)
        actions_.openGeneration(token);
}
void HomeLandingModel::openFile(const std::string &token) {
    if (std::ranges::any_of(allFiles_,[&](const auto &item){return item.token==token;}) && actions_.openFile)
        actions_.openFile(token);
}
void HomeLandingModel::browseGenerations() { if (actions_.browseGenerations) actions_.browseGenerations(); }
void HomeLandingModel::browseFiles() { if (actions_.browseFiles) actions_.browseFiles(); }
}
