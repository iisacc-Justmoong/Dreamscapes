#include "Dreamscapes/Views/Home/NativeHomeLanding.h"
#include "Dreamscapes/Views/Home/NativeHomeLocalDraft.h"
#include "Dreamscapes/Native/NativeGenerationMetadata.h"
#include <fstream>
#include <cmath>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace dreamscapes;
void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
int main(int argc,char **argv) {
    try {
        check(argc==2,"PNG fixture path missing");
        std::ifstream input(argv[1],std::ios::binary);
        const std::vector<std::uint8_t> png{std::istreambuf_iterator<char>(input),{}};
        check(!png.empty(),"PNG fixture missing");
        auto plain=native::readGenerationRecipe(png);
        check(plain && !plain->has_value(),"a PNG without a recipe reported invented data");
        const std::string json=R"({"model":"model-a","prompt":"a real prompt","negativePrompt":"blur","width":1024,"height":1024,"outputCount":1,"seed":-1,"resolvedSeed":42})";
        auto decorated=native::addGenerationRecipe(png,json);
        check(bool(decorated),"cannot prepare recipe PNG");
        auto read=native::readGenerationRecipe(*decorated);
        check(read && read->has_value() && **read==json,"saved generation recipe was not recovered");
        auto corrupt=*decorated; corrupt.back()^=1;
        check(!native::readGenerationRecipe(corrupt),"corrupt PNG was accepted");
        auto replacement=native::addGenerationRecipe(*decorated,"{}");
        check(replacement && native::readGenerationRecipe(*replacement) &&
              **native::readGenerationRecipe(*replacement)=="{}","recipe replacement was not read correctly");

        auto draft=home::NativeHomeLocalDraft::create();
        vm::Value recipe(vm::Object{{"model",vm::Value("model-a")},{"prompt",vm::Value("a real prompt")},
            {"negativePrompt",vm::Value("blur")},{"width",vm::Value(1024)},{"height",vm::Value(1024)},
            {"outputCount",vm::Value(1)},{"seed",vm::Value(-1)},{"resolvedSeed",vm::Value(42)}});
        check(!draft->canRestoreBasicSettings(recipe),"unavailable model could be restored");
        good(draft->setModelCatalog({{"model-a","Model A",true,false,{}}}));
        check(draft->canRestoreBasicSettings(recipe),"valid saved basic settings cannot be restored");
        good(draft->restoreBasicSettings(recipe));
        const auto snapshot=draft->model()->snapshot.get();
        check(snapshot.prompt=="a real prompt" && snapshot.negativePrompt=="blur" && snapshot.modelId=="model-a" &&
              snapshot.width==1024 && snapshot.height==1024 && snapshot.seed==42 && snapshot.outputCount==1,
              "restored settings did not reach the live composer");
        auto invalid=vm::object(recipe); invalid["width"]=vm::Value(1019);
        check(!draft->canRestoreBasicSettings(vm::Value(invalid)) && !draft->restoreBasicSettings(vm::Value(invalid)) &&
              draft->model()->snapshot.get()==snapshot,"unsupported dimensions changed the draft");

        std::string openedGeneration,openedFile; int allGenerations=0,allFiles=0,restores=0;
        auto model=std::make_shared<home::HomeLandingModel>(home::HomeLandingModel::Actions{
            .openGeneration=[&](auto token){openedGeneration=std::move(token);},
            .openFile=[&](auto token){openedFile=std::move(token);},
            .browseGenerations=[&]{++allGenerations;},.browseFiles=[&]{++allFiles;},
            .useSettings=[&](const vm::Value &value){check(value==recipe,"wrong recipe passed to restore");++restores;}});
        std::vector<home::RecentGenerationRow> generationRows;
        std::vector<vm::Value> entries;
        std::vector<home::RecentFileRow> fileRows;
        for (int i=0;i<6;++i) {
            auto n=std::to_string(i);
            generationRows.push_back({"g"+n,"key"+n,"generation "+n,"preview"+n,{},{},false});
            entries.emplace_back(vm::Object{{"generationRecipe",recipe},{"prompt",vm::Value("a real prompt")},
                {"modelName",vm::Value("Model A")},{"width",vm::Value(1536)},{"height",vm::Value(1024)},
                {"seed",vm::Value(42)},{"dateText",vm::Value("2026-12-11")}});
            fileRows.push_back({"f"+n,"file"+n,"file "+n,{},"filepreview"+n,{},{},{},false});
        }
        model->resize(1000,16,16,24); model->setHistory(generationRows,entries,"none",true); model->setFiles(fileRows,"none");
        check(model->hasLatest.get() && model->latestName.get()=="generation 0" && model->latestPrompt.get()=="a real prompt" &&
              model->latestMetadata.get().find("1024")!=std::string::npos &&
              model->latestMetadata.get().find("Seed 42")!=std::string::npos,"latest generation data was not projected");
        check(model->hasModel.get() && model->latestModel.get()=="Model A" &&
              model->hasResolution.get() && model->latestResolution.get()=="1536 × 1024" &&
              model->hasAspectRatio.get() && model->latestAspectRatio.get()=="3:2" &&
              model->hasSeed.get() && model->latestSeed.get()=="42" &&
              model->hasModified.get() && model->latestModified.get()=="2026-12-11" &&
              model->latestStatus.get()=="Completed",
              "featured generation metadata was not projected into the design's fields");
        check(model->generations.get().size()==4 && model->generations.get().front().token=="g1" &&
              model->files.get().size()==4,"featured generation was repeated or card rows were not bounded");
        model->openLatest(); model->useLatestSettings(); model->openGeneration("g2"); model->openFile("f2");
        model->browseGenerations(); model->browseFiles();
        check(openedGeneration=="g2" && openedFile=="f2" && restores==1 && allGenerations==1 && allFiles==1,
              "home actions did not reach their supplied handlers");
        model->resize(1000,32,16,24);
        check(std::abs(model->cardWidth.get()-226.0)<0.01,"card layout did not use the supplied LVUI spacing");
        model->resize(1000,-1,16,24);
        check(std::abs(model->cardWidth.get()-226.0)<0.01,"invalid spacing changed the card layout");
        model->resize(1248,16,16,24);
        check(std::abs(model->cardWidth.get()-300.0)<0.01 && std::abs(model->cardHeight.get()-290.0)<0.01 &&
              std::abs(model->heroImageWidth.get()-610.0)<0.01 && std::abs(model->heroHeight.get()-378.0)<0.01,
              "desktop geometry did not match the design at its reference width");
        model->resize(400,16,16,24);
        check(!model->heroWide.get() && model->generations.get().size()==2 && model->files.get().size()==2,
              "narrow layout did not retain horizontal cards or stack the hero");
        auto incomplete=entries;
        incomplete.front()=vm::Value(vm::Object{{"width",vm::Value(1024.5)},{"height",vm::Value(768)},
            {"seed",vm::Value(-1)}});
        model->setHistory(generationRows,incomplete,"none",false);
        check(!model->hasPrompt.get() && !model->hasModel.get() && !model->hasResolution.get() &&
              !model->hasAspectRatio.get() && !model->hasSeed.get() && !model->hasModified.get() &&
              model->latestStatus.get()=="Completed" && model->latestMetadata.get().empty(),
              "missing or invalid metadata retained or invented displayed values");
        model->setHistory({}, {}, "Unavailable", false); model->setFiles({},"Unavailable");
        openedGeneration.clear(); openedFile.clear(); model->openLatest(); model->openGeneration("g2"); model->openFile("f2");
        check(!model->hasLatest.get() && model->showGenerationsEmpty.get() && model->showFilesEmpty.get() &&
              !model->canUseSettings.get() && openedGeneration.empty() && openedFile.empty(),
              "empty state or stale action retained removed data");
    } catch (const std::exception &error) {std::cerr << error.what() << '\n'; return 1;}
}
