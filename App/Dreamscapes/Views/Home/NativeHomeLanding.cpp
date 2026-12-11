#include "NativeHomeLanding.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace dreamscapes::home {
HomeLandingModel::HomeLandingModel(Actions actions) : actions_(std::move(actions)) {}

void HomeLandingModel::setHistory(const std::vector<RecentGenerationRow> &rows,
        const std::vector<vm::Value> &entries, std::string emptyMessage, bool canRestore) {
    latestToken_.clear(); latestRecipe_ = {}; allGenerations_.clear();
    std::string name, preview, prompt, metadata, status, model, resolution, aspectRatio, seedText, modified;
    if (!rows.empty() && !entries.empty()) {
        const auto &entry = entries.front();
        latestToken_ = rows.front().token;
        latestRecipe_ = vm::get(entry, "generationRecipe");
        name = rows.front().name; preview = rows.front().preview;
        prompt = vm::text(vm::get(entry, "prompt"));
        model = vm::text(vm::get(entry, "modelName"));
        const auto width = vm::number(vm::get(entry, "width"));
        const auto height = vm::number(vm::get(entry, "height"));
        const auto seed = vm::number(vm::get(entry, "seed"),-1);
        // dateText comes from the storage provider's last-modified timestamp;
        // it is not the generation completion or creation time.
        modified = vm::text(vm::get(entry, "dateText"));
        status = "Completed";
        auto append = [&](std::string value) { if (!value.empty()) { if (!metadata.empty()) metadata += "  ·  "; metadata += value; } };
        append(model);
        // Only whole, bounded dimensions can be represented as an exact
        // resolution and reduced aspect ratio; malformed metadata is omitted.
        if (std::isfinite(width) && std::isfinite(height) && width > 0 && height > 0 &&
            width <= 65536 && height <= 65536 && std::floor(width) == width && std::floor(height) == height) {
            const auto w = static_cast<unsigned>(width), h = static_cast<unsigned>(height);
            const auto divisor = std::gcd(w, h);
            resolution = std::to_string(w) + " × " + std::to_string(h);
            aspectRatio = std::to_string(w / divisor) + ":" + std::to_string(h / divisor);
            append(resolution);
        }
        if (std::isfinite(seed) && seed>=0 && seed<=4294967295.0 && std::floor(seed)==seed) {
            seedText = std::to_string(static_cast<std::uint64_t>(seed));
            append("Seed " + seedText);
        }
        append(modified);
        for (std::size_t index = 1; index < rows.size(); ++index)
            allGenerations_.push_back({rows[index].token, rows[index].name, rows[index].preview, rows[index].summary});
    }
    (void)latestName.set(std::move(name)); (void)latestPreview.set(std::move(preview));
    (void)hasPrompt.set(!prompt.empty()); (void)latestPrompt.set(std::move(prompt));
    (void)hasMetadata.set(!metadata.empty()); (void)latestMetadata.set(std::move(metadata));
    (void)latestStatus.set(std::move(status));
    (void)hasModel.set(!model.empty()); (void)latestModel.set(std::move(model));
    (void)hasResolution.set(!resolution.empty()); (void)latestResolution.set(std::move(resolution));
    (void)hasAspectRatio.set(!aspectRatio.empty()); (void)latestAspectRatio.set(std::move(aspectRatio));
    (void)hasSeed.set(!seedText.empty()); (void)latestSeed.set(std::move(seedText));
    (void)hasModified.set(!modified.empty()); (void)latestModified.set(std::move(modified));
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
void HomeLandingModel::resize(double width, double gap, double heroInset, double heroGap) {
    const auto validMetric = [](double value) { return std::isfinite(value) && value >= 0 && value <= 1024; };
    if (!std::isfinite(width) || width < 0 || width > 8192 || !validMetric(gap) ||
        !validMetric(heroInset) || !validMetric(heroGap)) return;
    constexpr double minimum=190;
    visibleCount_ = std::clamp<std::size_t>(static_cast<std::size_t>(std::floor((width+gap)/(minimum+gap))),1,4);
    const auto available = std::max(1.0, width - gap * double(visibleCount_-1));
    const auto card = available / double(visibleCount_);
    (void)cardWidth.set(card); (void)cardHeight.set(std::clamp(card * 290.0 / 300.0,190.0,400.0));
    const bool wide = width >= 650;
    (void)heroWide.set(wide);
    const auto innerWidth = std::max(1.0, width - 2 * heroInset);
    // The design's 610 × 378 image occupies approximately half of the
    // padded feature panel. Preserve that proportion as the viewport changes.
    const auto imageWidth = wide ? std::max(1.0, (innerWidth - heroGap) * 610.0 / 1192.0) : innerWidth;
    (void)heroImageWidth.set(imageWidth);
    (void)heroHeight.set(std::clamp(imageWidth * 378.0 / 610.0, wide ? 220.0 : 180.0, 480.0));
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
