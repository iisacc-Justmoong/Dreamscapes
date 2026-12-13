#include "Dreamscapes/Native/NativeApplicationShell.h"
#include "NativeAssets.h"
#include <Document/CanvasSampling.h>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value,const char* message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}

// A controllable source isolates the shell's access projection from network,
// key storage and the separately tested trial and paid-verification policy.
class FakeProbe final : public dreamscapes::native::LicenseProbe {
  public:
    ii::core::Result<void> start(Completion value) override {completion=std::move(value);return {};}
    void stop() noexcept override {completion={};}
    Completion completion;
};
}

int main() {
    try {
        using namespace dreamscapes::native;
        using namespace iiSharedCanvas;
        ii::runtime::EventLoop loop;
        auto shell=NativeApplicationShell::create(queueReadySvg);
        auto probe=std::make_shared<FakeProbe>();
        auto license=LaunchLicense::create(loop,probe,LicenseFailureMode::viewOnly);
        shell->setLaunchLicense(license);
        Document document;document.extent={2,2};
        document.assets.emplace_back(RasterAsset{"pixels",makeRasterLayer(2,2,0xff123456)});
        document.layers.emplace_back(StaticBitmapLayer{{"paint","Paint"},StaticSource{"pixels"}});
        good(shell->documentSession()->attach(document,"Existing.iisc"));
        good(shell->navigate("editor"));good(license->start());
        check(shell->documentSession()->readOnly.get() && !shell->documentSession()->setLayerVisible("paint",false),
              "pending verification permitted editing");

        probe->completion({false,false,"trial_active",{},true,false,1'900'000'000,1'900'000'000,12});(void)loop.poll();
        check(license->licensed.get() && !shell->documentSession()->readOnly.get(),
              "the trial did not grant document access");
        auto preferences=shell->preferencesWorkspace();good(preferences->select("Account"));
        bool trialShown=false;
        for (const auto& field:preferences->fields.get()) if (field->id=="license" && field->value.get()=="Trial · 12 days remaining") trialShown=true;
        check(trialShown,"the account settings did not identify the local trial");
        check(preferences->accountGuidance.get()=="Verification may be required before the trial ends.",
              "trial guidance omitted the shorter verification lease");
        good(shell->documentSession()->setLayerVisible("paint",false));

        probe->completion({false,false,"trial_expired",{}});(void)loop.poll();
        check(shell->documentSession()->readOnly.get() && shell->documentSession()->dirty.get() &&
              shell->documentSession()->title.get()=="Existing.iisc" &&
              !shell->documentSession()->setLayerVisible("paint",true),
              "trial expiry permitted an edit or discarded the open draft");
        bool restrictedShown=false;
        for (const auto& field:preferences->fields.get())
            if (field->id=="license" && field->value.get().find("View-only")!=std::string::npos) restrictedShown=true;
        check(restrictedShown,"account settings did not identify view-only access");
        check(shell->notifications()->hasAction.get() && shell->notifications()->actionLabel.get()=="Open account" &&
              shell->notifications()->title.get()=="View-only mode", "view-only notification had no account action");
        shell->notifications()->activate();
        check(preferences->category.get()=="Account" && !shell->editorActive() &&
              shell->documentSession()->readOnly.get() && shell->documentSession()->dirty.get() &&
              shell->documentSession()->title.get()=="Existing.iisc", "account navigation lost the open read-only document");
        probe->completion({true,true,"licensed","owner",false,false,1'900'000'100});(void)loop.poll();
        check(!shell->documentSession()->readOnly.get(),"paid renewal did not restore document access");
        bool licensedShown=false;
        for (const auto& field:preferences->fields.get()) if (field->id=="license" && field->value.get()=="Licensed") licensedShown=true;
        check(licensedShown,"account settings retained view-only status after paid renewal");
        good(shell->documentSession()->setLayerVisible("paint",true));
        probe->completion({true,false,"annual_expired","owner",false,true});(void)loop.poll();
        check(shell->documentSession()->readOnly.get() && !shell->documentSession()->undo(),
              "annual expiry left document editing enabled");
        check(shell->notifications()->hasAction.get(),"renewal fixture did not queue the restriction notice");
        shell->notifications()->report("Unrelated failure");
        probe->completion({true,true,"licensed","owner",false,false,1'900'000'200});(void)loop.poll();
        check(!shell->documentSession()->readOnly.get() && shell->notifications()->current()=="Unrelated failure" &&
              !shell->notifications()->hasAction.get(),
              "renewal kept a stale view-only notice or discarded an unrelated notification");
        license->close();
    } catch (const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
