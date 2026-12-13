#include "Dreamscapes/Views/Preferences/NativePreferencesWorkspace.h"
#include <iostream>
#include <stdexcept>

void check(bool value,const char *message) {if (!value) throw std::runtime_error(message);}
void good(ii::core::Result<void> value) {if (!value) throw std::runtime_error(value.error().message);}
int main() {
    try {
        using namespace dreamscapes::preferences;
        auto model=WorkspaceModel::create({{"General","General"},{"Storage","Storage"}});
        check(model->category.get()=="General" && !model->available.get() && model->fields.get().empty(),
              "preferences appeared connected without a provider");
        good(model->select("Storage"));
        check(model->category.get()=="Storage" && !model->available.get(),"category selection failed");
        check(!model->select("unknown") && model->category.get()=="Storage","unknown category was accepted");
        auto account=WorkspaceModel::create({{"General","General"},{"Account","Account"}});
        std::string accountUrl;
        account->setAccountActions("society://","https://example.test/plans",[&](std::string_view url)->ii::core::Result<void> {
            accountUrl=url;
            if (url=="society://") return ii::core::fail(ii::core::ErrorCode::failed,"Society could not be opened");
            return {};
        });
        check(account->accountActionsAvailable.get() && !account->openLicensePricing() && accountUrl.empty(),
              "hidden account actions accepted a stale invocation");
        good(account->select("Account"));
        check(!account->openSocietyAccount() && accountUrl=="society://" &&
              account->status.get()=="Society could not be opened", "Society launch failure was not shown");
        good(account->openLicensePricing());
        check(accountUrl=="https://example.test/plans" && account->status.get()=="Settings unavailable",
              "the pricing action used the wrong destination or retained the previous error");
        good(model->setSnapshot("Storage",{{"path","Current location","/test",true}}));
        check(model->available.get() && model->fields.get().size()==1 && !model->fields.get()[0]->editable.get(),
              "settings were editable without a write provider");
        std::string accepted;
        model->setWriteHandler([&](std::string category,std::string key,std::string value)->ii::core::Result<void> {
            if (value=="bad") return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Rejected");
            accepted=category+"/"+key+"="+value; return {};
        });
        auto field=model->fields.get()[0];
        check(field->editable.get(),"connected settings are not editable");
        good(field->edit("/new"));
        check(accepted=="Storage/path=/new" && field->value.get()=="/new","edit did not reach the provider");
        check(!field->edit("bad") && field->value.get()=="/new","rejected edit changed accepted value");
        good(model->select("General"));
        check(!model->available.get() && model->fields.get().empty(),"unloaded category showed stale values");
        good(model->select("Storage"));
        check(model->fields.get().size()==1 && model->fields.get()[0]->value.get()=="/new",
              "category navigation lost provider state");
        const auto lastAccepted=accepted;
        check(!field->edit("/retired") && accepted==lastAccepted && model->fields.get()[0]->value.get()=="/new",
              "a retired preference field wrote after category navigation");
        model->setWriteHandler([&](std::string,std::string,std::string)->ii::core::Result<void> {
            return model->setSnapshot("Storage",{{"path","Current location","/provider",true}});
        });
        good(model->fields.get()[0]->edit("/stale"));
        check(model->fields.get()[0]->value.get()=="/provider",
              "reentrant provider snapshot was replaced with stale input");
        auto choices=WorkspaceModel::create({{"Image","Image"}});
        int writes=0;
        choices->setWriteHandler([&](std::string,std::string,std::string)->ii::core::Result<void> {++writes;return {};});
        good(choices->setSnapshot("Image",{{"model","Model","one",true,true}}));
        good(choices->setChoices("Image","model",{{"one","One"},{"two","Two"}},true));
        auto retiredChoice=choices->fields.get()[0];
        good(choices->setChoices("Image","model",{{"two","Two"},{"three","Three"}},true));
        check(!retiredChoice->select(2) && writes==0 && choices->fields.get()[0]->value.get()=="one",
              "a retired preference choice wrote after its catalogue changed");
        auto projection=WorkspaceModel::create({{"General","General"}});
        int projectionWrites=0;
        projection->setWriteHandler([&](std::string,std::string,std::string value)->ii::core::Result<void> {
            if (value=="reject") return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Rejected");
            ++projectionWrites;return {};
        });
        good(projection->setSnapshot("General",{{"name","Name","old",true}}));
        auto oldProjection=projection->fields.get()[0];
        check(!oldProjection->edit("reject"),"fixture did not expose a provider rejection");
        bool attemptedDuringProjection=false,acceptedDuringProjection=false;
        auto projectionObserver=projection->status.observe([&](const std::string &value,std::uint64_t) {
            if (value.empty() && !attemptedDuringProjection) {
                attemptedDuringProjection=true;acceptedDuringProjection=bool(oldProjection->edit("stale"));
            }
        });
        good(projection->setSnapshot("General",{{"name","Name","new",true}}));
        check(attemptedDuringProjection && !acceptedDuringProjection && projectionWrites==0 &&
              projection->fields.get()[0]->value.get()=="new",
              "a preference field wrote during replacement of its projection");
        auto navigation=WorkspaceModel::create({{"General","General"},{"Storage","Storage"}});
        good(navigation->setSnapshot("General",{{"a","A","a"}}));
        good(navigation->setSnapshot("Storage",{{"b","B","b"}}));
        bool redirected=false;
        auto redirect=navigation->category.observe([&](const std::string &value,std::uint64_t) {
            if (value=="Storage" && !redirected) {redirected=true;good(navigation->select("General"));}
        });
        good(navigation->select("Storage"));
        check(redirected && navigation->category.get()=="General" && navigation->categories.get()[0]->selected.get() &&
              !navigation->categories.get()[1]->selected.get() && navigation->fields.get()[0]->id=="a",
              "reentrant preference navigation displayed a stale category");

        auto integration=WorkspaceModel::create({{"General","General"},{"Integration","Integration"}});
        good(integration->setIntegrationTargets({{"x","X"},{"mastodon","Mastodon"}}));
        good(integration->select("Integration"));
        auto rows=integration->integrations.get();
        check(rows.size()==2 && !rows[0]->loginEnabled.get() && rows[0]->status.get()=="Manual publishing · API check unavailable" &&
              !rows[0]->requestLogin() && integration->status.get()=="Social sign-in is not configured",
              "an unavailable social provider appeared connected or authorized");
        std::string openedGuide;
        integration->setIntegrationGuideOpener([&](std::string_view url)->ii::core::Result<void> {openedGuide=url;return {};});
        good(rows[0]->requestGuide());
        check(integration->integrationGuideVisible.get() && integration->integrationGuideTitle.get()=="X" &&
              integration->integrationGuideText.get().find("does not yet support")!=std::string::npos &&
              !rows[0]->loginEnabled.get(),"platform requirements misrepresented account connection");
        good(integration->openIntegrationGuide());
        check(openedGuide.starts_with("https://developer.x.com/"),"guide did not open the official platform documentation");
        integration->cancelIntegrationSetup();
        check(!integration->integrationGuideVisible.get() && !integration->openIntegrationGuide(),"closed guide retained an active URL");
        good(integration->setManualIntegrationTargets({{"pixiv","Pixiv"},{"artstation","ArtStation"}}));
        check(integration->integrations.get().size()==2 && integration->manualIntegrations.get().size()==2 &&
              !integration->manualIntegrations.get()[0]->loginEnabled.get(),"manual destinations changed the connected-provider contract");
        good(integration->manualIntegrations.get()[0]->requestGuide());
        check(integration->integrationGuideTitle.get()=="Pixiv", "manual destination guide did not open");
        integration->cancelIntegrationSetup();
        std::string requested;
        integration->setIntegrationLoginHandler([&](std::string id)->ii::core::Result<void> {
            requested=std::move(id);return {};
        });
        check(rows[1]->loginEnabled.get(),"injected login action did not enable the matching rows");
        good(rows[1]->requestLogin());
        check(requested=="mastodon" && rows[1]->status.get()=="Not connected",
              "requesting login used the wrong platform or assumed authorization succeeded");
        good(integration->setIntegrationAccounts({"mastodon"}));
        check(rows[1]->status.get()=="Account configured" && rows[1]->buttonText.get()=="Connect" &&
              rows[0]->status.get()=="Manual publishing · API check unavailable","publishing accounts were not projected per platform");
        good(integration->select("General"));
        check(!rows[1]->requestLogin() && requested=="mastodon","a hidden Integration row accepted a stale action");
        good(integration->select("Integration"));
        good(integration->setIntegrationTargets({{"x","X"}}));
        check(!rows[0]->requestLogin(),"a replaced Integration row accepted a stale action");
        check(!integration->setIntegrationTargets({{"x","X"},{"x","Duplicate"}}) &&
              integration->integrations.get().size()==1,"duplicate platform identifiers replaced valid rows");
        auto replacing=WorkspaceModel::create({{"Integration","Integration"}});
        good(replacing->setIntegrationTargets({{"mastodon","Mastodon"}}));
        auto oldRow=replacing->integrations.get()[0];
        bool replaced=false;
        auto replaceDuringUpdate=oldRow->status.observe([&](const std::string &value,std::uint64_t) {
            if (value=="Account configured" && !replaced) {
                replaced=true;
                good(replacing->setIntegrationTargets({{"pinterest","Pinterest"}}));
                good(replacing->setIntegrationAccounts({"pinterest"}));
            }
        });
        good(replacing->setIntegrationAccounts({"mastodon"}));
        check(replaced && replacing->integrations.get().size()==1 &&
              replacing->integrations.get()[0]->id=="pinterest" &&
              replacing->integrations.get()[0]->status.get()=="Account configured" &&
              replacing->integrations.get()[0]->buttonText.get()=="Connect",
              "a reentrant integration update lost the latest catalogue or account");
    } catch (const std::exception &error) {std::cerr << error.what() << '\n'; return 1;}
}
