#include "NativePreferencesWorkspace.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>

namespace dreamscapes::preferences {
std::vector<CategorySpec> parseCatalog(std::string_view source) {
    std::vector<CategorySpec> result; std::set<std::string> seen;
    while (!source.empty()) {
        auto end=source.find('\n'); auto line=source.substr(0,end);
        auto split=line.find('|');
        if (split!=std::string_view::npos && split && split+1<line.size()) {
            std::string id(line.substr(0,split)),label(line.substr(split+1));
            if (seen.insert(id).second) result.push_back({std::move(id),std::move(label)});
        }
        if (end==std::string_view::npos) break;
        source.remove_prefix(end+1);
    }
    return result;
}
WorkspaceModel::WorkspaceModel(std::vector<CategorySpec> catalog) : catalog_(std::move(catalog)) {
    if (catalog_.empty()) throw std::invalid_argument("Preferences catalog is empty");
}
std::shared_ptr<WorkspaceModel> WorkspaceModel::create(std::vector<CategorySpec> catalog) {
    auto model=std::shared_ptr<WorkspaceModel>(new WorkspaceModel(std::move(catalog))); model->start(); return model;
}
void WorkspaceModel::start() {
    std::vector<std::shared_ptr<Category>> result;
    for (const auto &entry:catalog_) {
        auto row=std::make_shared<Category>(); row->id=entry.id; row->label=entry.label;
        row->owner=shared_from_this(); result.push_back(std::move(row));
    }
    (void)categories.set(std::move(result));
    const auto general=std::ranges::find_if(catalog_,[](const auto &item){return item.id=="General";});
    (void)select(general==catalog_.end()?catalog_.front().id:general->id);
}
ii::core::Result<void> WorkspaceModel::writable() const {
    if (owner_!=std::this_thread::get_id())
        return ii::core::fail(ii::core::ErrorCode::wrong_executor,"Preferences require their owner thread");
    return {};
}
ii::core::Result<void> WorkspaceModel::select(std::string_view id) {
    if (auto valid=writable(); !valid) return valid;
    if (std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category");
    if (id!="Integration" && !integrationSetup.get().empty()) cancelIntegrationSetup();
    if (selecting_) {(void)category.set(std::string(id));selectionPending_=true;return {};}
    selecting_=true;
    try {
        (void)category.set(std::string(id));
        do {
            selectionPending_=false;
            const auto current=category.get();
            for (const auto &entry:categories.get()) {
                (void)entry->selected.set(entry->id==current);
                if (selectionPending_ || category.get()!=current) {selectionPending_=true;break;}
            }
            if (selectionPending_) continue;
            project();
            if (category.get()!=current) selectionPending_=true;
        } while (selectionPending_);
        selecting_=false;return {};
    } catch (...) {selecting_=false;throw;}
}
ii::core::Result<void> WorkspaceModel::setSnapshot(std::string id,std::vector<FieldSpec> values) {
    if (auto valid=writable(); !valid) return valid;
    if (std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category");
    std::set<std::string> keys;
    for (const auto &value:values) if (value.id.empty() || !keys.insert(value.id).second)
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Preferences fields require unique identifiers");
    snapshots_[id]=std::move(values); ++snapshotRevision_;
    if (id==category.get()) project();
    return {};
}
ii::core::Result<void> WorkspaceModel::clearSnapshot(std::string_view id) {
    if (auto valid=writable(); !valid) return valid;
    if (std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category");
    snapshots_.erase(std::string(id)); ++snapshotRevision_;
    if (category.get()==id) project();
    return {};
}
ii::core::Result<void> WorkspaceModel::setChoices(std::string id,std::string key,std::vector<Choice> values,bool available) {
    if (auto valid=writable(); !valid) return valid;
    if (key.empty() || std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category or field");
    std::set<std::string> keys;
    for (const auto &value:values) if (value.key.empty() || value.label.empty() || !keys.insert(value.key).second)
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Preference choices require unique identifiers and labels");
    auto &state=choices_[{id,key}];
    if (state.entries==values && state.available==available) return {};
    state={std::move(values),available};
    if (id==category.get()) {
        if (projecting_) {projectionPending_=true;return {};}
        const auto snapshot=snapshots_.find(id);
        if (snapshot!=snapshots_.end()) {
            const auto spec=std::ranges::find_if(snapshot->second,[&](const auto &entry){return entry.id==key && entry.choice;});
            if (spec!=snapshot->second.end()) {
                auto next=fields.get();
                for (auto &field:next) if (field->id==key) {field=makeField(id,*spec);break;}
                (void)fields.set(std::move(next));
            }
        }
    }
    return {};
}
bool WorkspaceModel::fieldEditable(const std::string &id,const FieldSpec &spec) const {
    if (!spec.writable || !writeHandler(id)) return false;
    if (!spec.choice) return true;
    const auto state=choices_.find({id,spec.id});
    return state!=choices_.end() && state->second.available;
}
std::shared_ptr<Field> WorkspaceModel::makeField(const std::string &id,const FieldSpec &entry) {
    auto field=std::make_shared<Field>(); field->id=entry.id; field->label=entry.label;
    field->category=id; field->owner=shared_from_this(); field->isChoice=entry.choice;
    field->projectionVersion_=projectionVersion_;
    (void)field->value.set(entry.value); (void)field->editable.set(fieldEditable(id,entry));
    if (entry.choice) {
        const auto state=choices_.find({id,entry.id});
        const bool available=state!=choices_.end() && state->second.available;
        field->choiceKeys.push_back({}); field->options.push_back(available?"No default":"Model catalogue unavailable");
        if (available) for (const auto &choice:state->second.entries) {
            field->choiceKeys.push_back(choice.key); field->options.push_back(choice.label);
        }
        auto current=std::ranges::find(field->choiceKeys,entry.value);
        if (current==field->choiceKeys.end()) {
            field->choiceKeys.push_back(entry.value); field->options.push_back("Unavailable saved model");
            current=field->choiceKeys.end()-1;
        }
        (void)field->index.set(int(current-field->choiceKeys.begin()));
    }
    return field;
}
void WorkspaceModel::project() {
    if (projecting_) {projectionPending_=true;return;}
    projecting_=true;
    try {
        do {
            projectionPending_=false;++projectionVersion_;
            const auto current=category.get();
            const auto found=snapshots_.find(current);
            const bool hasSnapshot=found!=snapshots_.end();
            std::vector<std::shared_ptr<Field>> result;
            if (hasSnapshot) for (const auto &entry:found->second) result.push_back(makeField(current,entry));
            const auto message=categoryStatus_.find(current);
            const auto nextStatus=message!=categoryStatus_.end()?message->second:
                hasSnapshot?std::string{}:"Settings unavailable";
            (void)available.set(hasSnapshot);
            if (projectionPending_ || category.get()!=current) {projectionPending_=true;continue;}
            (void)status.set(nextStatus);
            if (projectionPending_ || category.get()!=current) {projectionPending_=true;continue;}
            (void)fields.set(std::move(result));
            if (category.get()!=current) projectionPending_=true;
        } while (projectionPending_);
        projecting_=false;
    } catch (...) {projecting_=false;throw;}
}
void WorkspaceModel::setAccountActions(std::string societyUrl,std::string pricingUrl,AccountUrlOpener opener) {
    if (!writable()) return;
    societyUrl_=std::move(societyUrl);pricingUrl_=std::move(pricingUrl);accountUrlOpener_=std::move(opener);
    (void)accountActionsAvailable.set(!societyUrl_.empty() && !pricingUrl_.empty() && bool(accountUrlOpener_));
}
ii::core::Result<void> WorkspaceModel::openAccountUrl(const std::string &url) {
    if (auto valid=writable();!valid) return valid;
    if (category.get()!="Account")
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account link is unavailable");
    if (url.empty() || !accountUrlOpener_) {
        (void)setCategoryStatus("Account","Account link is unavailable");
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account link is unavailable");
    }
    auto open=accountUrlOpener_;
    const auto destination=url;
    auto result=open(destination);
    (void)setCategoryStatus("Account",result?std::string{}:result.error().message);
    return result;
}
ii::core::Result<void> WorkspaceModel::openSocietyAccount() {return openAccountUrl(societyUrl_);}
ii::core::Result<void> WorkspaceModel::openLicensePricing() {return openAccountUrl(pricingUrl_);}
void WorkspaceModel::setWriteHandler(WriteHandler value) {
    if (!writable()) return;
    write_=std::move(value);
    if (projecting_) {projectionPending_=true;return;}
    auto snapshot=snapshots_.find(category.get());
    if (snapshot==snapshots_.end()) return;
    for (const auto &field:fields.get()) {
        auto spec=std::ranges::find_if(snapshot->second,[&](const auto &item){return item.id==field->id;});
        (void)field->editable.set(spec!=snapshot->second.end() && fieldEditable(category.get(),*spec));
    }
}
WorkspaceModel::WriteHandler WorkspaceModel::writeHandler(std::string_view category) const {
    const auto found=categoryWrites_.find(category);
    return found==categoryWrites_.end()?write_:found->second;
}
ii::core::Result<void> WorkspaceModel::setCategoryWriteHandler(std::string id,WriteHandler handler) {
    if (auto valid=writable(); !valid) return valid;
    if (std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category");
    if (handler) categoryWrites_[id]=std::move(handler); else categoryWrites_.erase(id);
    if (category.get()==id) {
        if (projecting_) {projectionPending_=true;return {};}
        const auto snapshot=snapshots_.find(id);
        if (snapshot!=snapshots_.end()) for (const auto &field:fields.get()) {
            const auto spec=std::ranges::find_if(snapshot->second,[&](const auto &item){return item.id==field->id;});
            (void)field->editable.set(spec!=snapshot->second.end() && fieldEditable(id,*spec));
        }
    }
    return {};
}
ii::core::Result<void> WorkspaceModel::setCategoryStatus(std::string id,std::string message) {
    if (auto valid=writable(); !valid) return valid;
    if (std::ranges::none_of(catalog_,[&](const auto &entry){return entry.id==id;}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preferences category");
    if (message.empty()) categoryStatus_.erase(id); else categoryStatus_[id]=message;
    if (projecting_ && category.get()==id) projectionPending_=true;
    if (category.get()==id) (void)status.set(message.empty() && !snapshots_.contains(id)?"Settings unavailable":message);
    return {};
}
ii::core::Result<void> WorkspaceModel::setIntegrationTargets(std::vector<IntegrationSpec> targets) {
    if (auto valid=writable();!valid) return valid;
    if (std::ranges::none_of(catalog_,[](const auto &item){return item.id=="Integration";}))
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Integration preferences are unavailable");
    std::set<std::string> identifiers;
    std::vector<std::shared_ptr<IntegrationTarget>> rows;rows.reserve(targets.size());
    for (auto &target:targets) {
        if (target.id.empty() || target.label.empty() || !identifiers.insert(target.id).second)
            return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Integration platforms require unique identifiers and names");
        auto row=std::make_shared<IntegrationTarget>();row->id=std::move(target.id);row->label=std::move(target.label);
        row->owner=shared_from_this();rows.push_back(std::move(row));
    }
    (void)integrations.set(std::move(rows));
    if (auto snapshot=setSnapshot("Integration",{});!snapshot) return snapshot;
    updateIntegrationRows();return {};
}
ii::core::Result<void> WorkspaceModel::setManualIntegrationTargets(std::vector<IntegrationSpec> values) {
    if (auto valid=writable();!valid) return valid;
    std::set<std::string> ids;
    for (const auto &row:integrations.get()) ids.insert(row->id);
    std::vector<std::shared_ptr<IntegrationTarget>> rows;rows.reserve(values.size());
    for (auto &value:values) {
        if (value.id.empty() || value.label.empty() || !ids.insert(value.id).second)
            return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Manual platforms require unique identifiers and names");
        auto row=std::make_shared<IntegrationTarget>();row->id=std::move(value.id);row->label=std::move(value.label);
        row->owner=shared_from_this();(void)row->status.set("Manual publishing · API check unavailable");
        (void)row->buttonText.set("Manual");rows.push_back(std::move(row));
    }
    (void)manualIntegrations.set(std::move(rows));return {};
}
ii::core::Result<void> WorkspaceModel::setIntegrationAccounts(std::vector<std::string> accounts) {
    if (auto valid=writable();!valid) return valid;
    std::ranges::sort(accounts);accounts.erase(std::unique(accounts.begin(),accounts.end()),accounts.end());
    integrationAccounts_=std::move(accounts);updateIntegrationRows();return {};
}
ii::core::Result<void> WorkspaceModel::setIntegrationVerifications(std::vector<IntegrationVerification> values) {
    if (auto valid=writable();!valid) return valid;
    std::map<std::string,IntegrationVerification,std::less<>> next;
    for (auto &value:values) {
        if (value.id.empty() || next.contains(value.id))
            return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Verification targets require unique identifiers");
        auto id=value.id;next.emplace(std::move(id),std::move(value));
    }
    integrationVerifications_=std::move(next);updateIntegrationRows();return {};
}
void WorkspaceModel::setIntegrationLoginHandler(IntegrationLoginHandler handler) {
    if (!writable()) return;
    integrationLogin_=std::move(handler);updateIntegrationRows();
}
void WorkspaceModel::setIntegrationVerifyHandler(IntegrationLoginHandler handler) {
    if (!writable()) return;
    integrationVerify_=std::move(handler);updateIntegrationRows();
}
void WorkspaceModel::setIntegrationGuideOpener(std::function<ii::core::Result<void>(std::string_view)> handler) {
    if (writable()) integrationGuideOpener_=std::move(handler);
}
ii::core::Result<void> WorkspaceModel::openIntegrationGuide() {
    if (auto valid=writable();!valid) return valid;
    if (!integrationGuideVisible.get() || integrationGuideUrl_.empty() || !integrationGuideOpener_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Platform documentation is unavailable");
    return integrationGuideOpener_(integrationGuideUrl_);
}
void WorkspaceModel::setIntegrationSetupHandlers(IntegrationSetupHandler begin,IntegrationSetupHandler finish,std::function<void()> cancel) {
    if (!writable()) return;
    if ((!begin || !finish) && !integrationSetup.get().empty()) cancelIntegrationSetup();
    integrationBegin_=std::move(begin);integrationFinish_=std::move(finish);
    integrationCancel_=std::move(cancel);
}
void WorkspaceModel::setMastodonManualHandler(IntegrationSetupHandler handler) {
    if (writable()) mastodonManual_=std::move(handler);
}
void WorkspaceModel::setPinterestSetupHandlers(PinterestBeginHandler begin,IntegrationSetupHandler exchange,PinterestBoardHandler board) {
    if (!writable()) return;
    if ((!begin || !exchange || !board) && integrationSetup.get()=="pinterest") cancelIntegrationSetup();
    pinterestBegin_=std::move(begin);pinterestExchange_=std::move(exchange);pinterestBoard_=std::move(board);
}
void WorkspaceModel::setPinterestCallbackHandlers(PrepareCallbackHandler prepare,CopyCallbackHandler copy) {
    if (!writable()) return;
    pinterestPrepareCallback_=std::move(prepare);pinterestCopyCallback_=std::move(copy);
}
void WorkspaceModel::setIntegrationReloadHandler(IntegrationSetupHandler reload) {
    if (writable()) integrationReload_=std::move(reload);
}
void WorkspaceModel::setIntegrationBoards(std::vector<std::string> values) {
    if (!writable() || integrationSetup.get()!="pinterest") return;
    (void)integrationBoardIndex.set(0);(void)integrationHasBoards.set(!values.empty());
    (void)integrationBoards.set(std::move(values));(void)integrationActionText.set("Connect");
}
ii::core::Result<void> WorkspaceModel::showIntegrationSetup(std::string provider) {
    if (auto valid=writable();!valid) return valid;
    if (category.get()!="Integration" ||
        (provider=="mastodon" && (!integrationBegin_ || !integrationFinish_)) ||
        (provider=="pinterest" && (!pinterestBegin_ || !pinterestExchange_ || !pinterestBoard_)) ||
        (provider!="mastodon" && provider!="pinterest"))
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account setup is unavailable");
    (void)integrationCode.set({});(void)integrationServer.set({});(void)integrationSetupStatus.set({});
    (void)integrationClientId.set({});(void)integrationClientSecret.set({});(void)integrationRedirect.set({});
    (void)integrationBoards.set({});(void)integrationHasBoards.set(false);(void)integrationBoardIndex.set(0);
    preparedCallback_.clear();(void)integrationDeviceCallback.set(false);(void)integrationMastodonManual.set(false);
    (void)integrationActionText.set(provider=="pinterest"?"Load boards":"Connect");
    (void)integrationBusy.set(false);(void)integrationSetup.set(std::move(provider));updateIntegrationRows();return {};
}
ii::core::Result<void> WorkspaceModel::beginIntegrationSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationBusy.get())
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account setup is unavailable");
    (void)integrationCode.set({});
    ii::core::Result<void> result=ii::core::fail(ii::core::ErrorCode::unsupported,"Account setup is unavailable");
    if (integrationSetup.get()=="mastodon" && integrationBegin_) {
        (void)integrationMastodonManual.set(false);result=integrationBegin_(integrationServer.get());
    }
    else if (integrationSetup.get()=="pinterest" && pinterestBegin_) {
        auto secret=integrationClientSecret.get();(void)integrationClientSecret.set({});
        (void)integrationBoards.set({});(void)integrationHasBoards.set(false);(void)integrationActionText.set("Load boards");
        result=pinterestBegin_(integrationClientId.get(),std::move(secret),integrationRedirect.get());
    }
    if (!result) (void)integrationSetupStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::beginManualMastodonSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="mastodon" || integrationBusy.get() || !mastodonManual_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Manual authorization is unavailable");
    (void)integrationCode.set({});(void)integrationMastodonManual.set(true);
    auto result=mastodonManual_(integrationServer.get());
    if (!result) (void)integrationSetupStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::finishIntegrationSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationBusy.get())
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account setup is unavailable");
    auto code=integrationCode.get();(void)integrationCode.set({});
    ii::core::Result<void> result=ii::core::fail(ii::core::ErrorCode::unsupported,"Account setup is unavailable");
    if (integrationSetup.get()=="mastodon" && integrationFinish_) result=integrationFinish_(std::move(code));
    else if (integrationSetup.get()=="pinterest" && integrationHasBoards.get() && pinterestBoard_) result=pinterestBoard_(integrationBoardIndex.get());
    else if (integrationSetup.get()=="pinterest" && pinterestExchange_) result=pinterestExchange_(std::move(code));
    if (!result) (void)integrationSetupStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::reloadIntegrationSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get().empty() || integrationBusy.get() || !integrationReload_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Local account reload is unavailable");
    auto result=integrationReload_(integrationSetup.get());
    if (!result) (void)integrationSetupStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::prepareIntegrationCallback() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="pinterest" || integrationBusy.get() || !pinterestPrepareCallback_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Device callback is unavailable");
    preparedCallback_.clear();(void)integrationDeviceCallback.set(false);(void)integrationCode.set({});
    auto result=pinterestPrepareCallback_();
    if (!result) {(void)integrationSetupStatus.set(result.error().message);return std::unexpected(result.error());}
    preparedCallback_=*result;(void)integrationRedirect.set(*result);(void)integrationDeviceCallback.set(true);
    (void)integrationSetupStatus.set("Register this exact callback with Pinterest before opening authorization.");return {};
}
ii::core::Result<void> WorkspaceModel::copyIntegrationCallback() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="pinterest" || integrationRedirect.get().empty() || !pinterestCopyCallback_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Callback copy is unavailable");
    auto result=pinterestCopyCallback_(integrationRedirect.get());
    (void)integrationSetupStatus.set(result?"Callback URL copied":"Cannot copy the callback URL");return result;
}
void WorkspaceModel::editIntegrationRedirect(std::string value) {
    if (!writable() || integrationSetup.get()!="pinterest") return;
    if (integrationDeviceCallback.get() && value!=preparedCallback_) {
        if (integrationCancel_) integrationCancel_();
        preparedCallback_.clear();(void)integrationDeviceCallback.set(false);
    }
    (void)integrationRedirect.set(std::move(value));
}
void WorkspaceModel::cancelIntegrationSetup() {
    if (!writable()) return;
    if (!integrationSetup.get().empty() && integrationCancel_) integrationCancel_();
    (void)integrationCode.set({});(void)integrationServer.set({});(void)integrationSetupStatus.set({});
    (void)integrationVerificationStatus.set({});
    (void)integrationClientId.set({});(void)integrationClientSecret.set({});(void)integrationRedirect.set({});
    (void)integrationBoards.set({});(void)integrationHasBoards.set(false);(void)integrationBoardIndex.set(0);
    preparedCallback_.clear();(void)integrationDeviceCallback.set(false);(void)integrationMastodonManual.set(false);
    integrationGuideUrl_.clear();(void)integrationGuideVisible.set(false);
    (void)integrationGuideTitle.set({});(void)integrationGuideText.set({});
    (void)integrationBusy.set(false);(void)integrationSetup.set({});
}
void WorkspaceModel::setIntegrationSetupStatus(std::string value,bool busy) {
    if (!writable() || integrationSetup.get().empty()) return;
    (void)integrationSetupStatus.set(std::move(value));(void)integrationBusy.set(busy);
}
void WorkspaceModel::setBufferHandlers(BufferAction begin,IntegrationSetupHandler finish,BufferAction refresh,
    BufferChoice organization,BufferChoice channel,BufferAction acknowledge,BufferAction disconnect) {
    if (!writable()) return;
    bufferBegin_=std::move(begin);bufferFinish_=std::move(finish);bufferRefresh_=std::move(refresh);
    bufferChooseOrganization_=std::move(organization);bufferChooseChannel_=std::move(channel);
    bufferAcknowledge_=std::move(acknowledge);
    bufferDisconnect_=std::move(disconnect);
}
ii::core::Result<void> WorkspaceModel::showBufferSetup() {
    if (auto valid=writable();!valid) return valid;
    if (category.get()!="Integration" || !integrationSetup.get().empty())
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer setup is unavailable");
    (void)integrationCode.set({});(void)integrationSetup.set("buffer");return {};
}
ii::core::Result<void> WorkspaceModel::beginBufferSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferBegin_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer setup is unavailable");
    auto result=bufferBegin_();if (!result) (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::finishBufferSetup() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferFinish_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer setup is unavailable");
    auto callback=integrationCode.get();(void)integrationCode.set({});
    auto result=bufferFinish_(std::move(callback));if (!result) (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::refreshBufferOrganizations() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferRefresh_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer account is unavailable");
    auto result=bufferRefresh_();if (!result) (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::chooseBufferOrganization(int index) {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferChooseOrganization_ || index<0 ||
        static_cast<std::size_t>(index)>=bufferOrganizations.get().size())
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Choose a Buffer organization");
    (void)bufferOrganizationIndex.set(index);(void)bufferChannelIndex.set(-1);(void)bufferChannels.set({});
    auto result=bufferChooseOrganization_(index);if (!result) (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::chooseBufferChannel(int index) {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferChooseChannel_ || index<0 ||
        static_cast<std::size_t>(index)>=bufferChannels.get().size())
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Choose a Buffer channel");
    auto result=bufferChooseChannel_(index);if (result) (void)bufferChannelIndex.set(index);else (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::acknowledgeBufferQueue() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferAcknowledge_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer queue confirmation is unavailable");
    auto result=bufferAcknowledge_();if (!result) (void)bufferStatus.set(result.error().message);return result;
}
ii::core::Result<void> WorkspaceModel::disconnectBuffer() {
    if (auto valid=writable();!valid) return valid;
    if (integrationSetup.get()!="buffer" || bufferBusy.get() || !bufferDisconnect_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Buffer account is unavailable");
    auto result=bufferDisconnect_();if (!result) (void)bufferStatus.set(result.error().message);return result;
}
void WorkspaceModel::setBufferOrganizations(std::vector<std::string> values) {
    if (!writable()) return;(void)bufferOrganizationIndex.set(-1);(void)bufferChannelIndex.set(-1);
    (void)bufferChannels.set({});(void)bufferOrganizations.set(std::move(values));
}
void WorkspaceModel::setBufferChannels(std::vector<std::string> values) {
    if (!writable()) return;(void)bufferChannelIndex.set(-1);(void)bufferChannels.set(std::move(values));
}
void WorkspaceModel::setBufferStatus(std::string value,bool busy) {
    if (!writable()) return;(void)bufferStatus.set(std::move(value));(void)bufferBusy.set(busy);
}
void WorkspaceModel::updateIntegrationRows() {
    if (std::ranges::none_of(catalog_,[](const auto &item){return item.id=="Integration";})) return;
    if (updatingIntegrations_) {integrationUpdatePending_=true;return;}
    updatingIntegrations_=true;
    try {
        do {
            integrationUpdatePending_=false;
            // Observers can replace the catalogue or accounts while a row is being
            // updated. Keep rows alive and restart with the latest inputs in that case.
            const auto rows=integrations.get();
            const auto accounts=integrationAccounts_;
            const auto verifications=integrationVerifications_;
            const bool canLogin=bool(integrationLogin_);
            const bool canVerify=bool(integrationVerify_);
            for (const auto &row:rows) {
                const bool automatic=row->id=="mastodon" || row->id=="pinterest";
                const bool configured=automatic && std::ranges::find(accounts,row->id)!=accounts.end();
                const auto result=verifications.find(row->id);
                const bool checking=result!=verifications.end() && result->second.checking;
                (void)row->status.set(configured && result!=verifications.end() && !result->second.summary.empty()?result->second.summary:
                    configured?"Account configured":automatic?"Not connected":"Manual publishing · API check unavailable");
                if (integrationUpdatePending_) break;
                (void)row->buttonText.set(automatic?"Connect":"Manual");
                if (integrationUpdatePending_) break;
                (void)row->loginEnabled.set(canLogin && automatic);
                if (integrationUpdatePending_) break;
                (void)row->verifyVisible.set(automatic);
                if (integrationUpdatePending_) break;
                (void)row->verifyEnabled.set(canVerify && configured && !checking);
                if (integrationUpdatePending_) break;
            }
            if (!integrationUpdatePending_) {
                const auto open=integrationSetup.get();const auto found=verifications.find(open);
                const bool configured=std::ranges::find(accounts,open)!=accounts.end();
                (void)integrationVerificationStatus.set(configured && found!=verifications.end() && !found->second.summary.empty()?
                    "Saved connection: "+found->second.summary:std::string{});
            }
            if (!integrationUpdatePending_)
                (void)setCategoryStatus("Integration",canLogin?std::string{}:"Social sign-in is not configured");
        } while (integrationUpdatePending_);
        updatingIntegrations_=false;
    } catch (...) {updatingIntegrations_=false;throw;}
}
ii::core::Result<void> WorkspaceModel::requestIntegrationLogin(const IntegrationTarget *row) {
    if (auto valid=writable();!valid) return valid;
    if (!row || category.get()!="Integration" ||
        std::ranges::none_of(integrations.get(),[&](const auto &item){return item.get()==row;}))
        return ii::core::fail(ii::core::ErrorCode::closed,"Integration target is no longer active");
    if (!row->loginEnabled.get()) return ii::core::fail(ii::core::ErrorCode::unsupported,"This platform uses manual publishing");
    auto handler=integrationLogin_;
    if (!handler) return ii::core::fail(ii::core::ErrorCode::unsupported,"Social sign-in is not configured");
    auto result=handler(row->id);
    if (!result) (void)setCategoryStatus("Integration",result.error().message);
    return result;
}
ii::core::Result<void> IntegrationTarget::requestLogin() {
    if (auto model=owner.lock()) return model->requestIntegrationLogin(this);
    return ii::core::fail(ii::core::ErrorCode::closed,"Preferences workspace is closed");
}
ii::core::Result<void> WorkspaceModel::requestIntegrationVerification(const IntegrationTarget *row) {
    if (auto valid=writable();!valid) return valid;
    if (!row || category.get()!="Integration" || !integrationSetup.get().empty() ||
        std::ranges::none_of(integrations.get(),[&](const auto &item){return item.get()==row;}))
        return ii::core::fail(ii::core::ErrorCode::closed,"Integration target is no longer active");
    if (!row->verifyEnabled.get() || !integrationVerify_)
        return ii::core::fail(ii::core::ErrorCode::unsupported,"Account verification is unavailable");
    auto handler=integrationVerify_;auto result=handler(row->id);
    if (!result) (void)setCategoryStatus("Integration",result.error().message);
    return result;
}
ii::core::Result<void> IntegrationTarget::requestVerification() {
    if (auto model=owner.lock()) return model->requestIntegrationVerification(this);
    return ii::core::fail(ii::core::ErrorCode::closed,"Preferences workspace is closed");
}
ii::core::Result<void> WorkspaceModel::requestIntegrationGuide(const IntegrationTarget *row) {
    if (auto valid=writable();!valid) return valid;
    if (!row || category.get()!="Integration" || !integrationSetup.get().empty() ||
        (std::ranges::none_of(integrations.get(),[&](const auto &item){return item.get()==row;}) &&
         std::ranges::none_of(manualIntegrations.get(),[&](const auto &item){return item.get()==row;})))
        return ii::core::fail(ii::core::ErrorCode::closed,"Integration target is no longer active");
    struct Guide {std::string_view id,url,text;};
    static constexpr Guide guides[]={
        {"x","https://developer.x.com/en/docs/x-api/getting-started/getting-access-to-the-x-api","An X developer app and an eligible API plan are required. Usage may be billed to the developer account. Dreamscapes does not yet support connecting your X app; use the platform to publish."},
        {"facebook","https://developers.facebook.com/docs/pages-api/overview","Page publishing requires a Page, the relevant permissions and any required Meta review. Dreamscapes does not yet connect Facebook; use the platform to publish."},
        {"instagram","https://developers.facebook.com/docs/instagram-platform/","A professional account, publishing permissions and any required Meta review are needed. API media must meet Meta's access requirements. Dreamscapes does not yet connect Instagram; use the platform to publish."},
        {"threads","https://developers.facebook.com/docs/threads/","Threads publishing requires an eligible app, user authorization and publishing permission. Dreamscapes does not yet connect Threads; use the platform to publish."},
        {"pinterest","https://developers.pinterest.com/docs/getting-started/connect-app/","Register your own app, obtain Pinterest approval, register the callback and authorize the requested permissions. Then connect and select a board in Preferences. Approval and account capabilities remain subject to Pinterest."},
        {"tumblr","https://www.tumblr.com/docs/en/api/v2","A Tumblr blog and a developer app with publishing authorization are required. Dreamscapes does not yet connect Tumblr; use the platform to publish."},
        {"mastodon","https://docs.joinmastodon.org/client/intro/","Choose your own Mastodon server, authorize the app and check the connection in Preferences. The server must support the required authorization flow."},
        {"linkedin","https://learn.microsoft.com/en-us/linkedin/consumer/integrations/self-serve/share-on-linkedin","LinkedIn app and product permissions are required; organization publishing can require additional approval. Dreamscapes does not yet connect LinkedIn; use the platform to publish."},
        {"youtube","https://developers.google.com/youtube/terms/developer-policies","YouTube requires an authorized API client and explicit upload consent. Dreamscapes does not provide user-owned Google API project connections. Export a video and upload through YouTube."},
        {"pixiv","https://www.pixiv.help/hc/en-us","Dreamscapes does not provide an official Pixiv publishing connection. Export your media and publish on Pixiv."},
        {"artstation","https://help.artstation.com/","Dreamscapes does not provide an official ArtStation publishing connection. Export your media and publish on ArtStation."}
    };
    const auto found=std::ranges::find_if(guides,[&](const auto &guide){return guide.id==row->id;});
    if (found==std::end(guides)) return ii::core::fail(ii::core::ErrorCode::unsupported,"No platform guide is available");
    integrationGuideUrl_=found->url;(void)integrationGuideTitle.set(row->label);
    (void)integrationGuideText.set(std::string(found->text));(void)integrationGuideVisible.set(true);
    (void)integrationSetup.set("guide:"+row->id);return {};
}
ii::core::Result<void> IntegrationTarget::requestGuide() {
    if (auto model=owner.lock()) return model->requestIntegrationGuide(this);
    return ii::core::fail(ii::core::ErrorCode::closed,"Preferences workspace is closed");
}
ii::core::Result<void> WorkspaceModel::edit(std::string_view id,std::string_view key,std::string value) {
    if (auto valid=writable(); !valid) return valid;
    auto handler=writeHandler(id);
    if (id!=category.get() || !handler) return ii::core::fail(ii::core::ErrorCode::closed,"Setting is unavailable");
    auto snapshot=snapshots_.find(id);
    if (snapshot==snapshots_.end()) return ii::core::fail(ii::core::ErrorCode::closed,"Setting is unavailable");
    auto spec=std::ranges::find_if(snapshot->second,[&](const auto &entry){return entry.id==key && entry.writable;});
    if (spec==snapshot->second.end()) return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Setting is not writable");
    if (spec->choice) {
        const auto state=choices_.find({std::string(id),std::string(key)});
        if (state==choices_.end() || !state->second.available)
            return ii::core::fail(ii::core::ErrorCode::closed,"Preference choices are unavailable");
        if (!value.empty() && value!=spec->value &&
            std::ranges::none_of(state->second.entries,[&](const auto &entry){return entry.key==value;}))
            return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preference choice");
    }
    // The provider owns validation and persistence; rejected values never become accepted state.
    const auto revision=snapshotRevision_;
    if (auto result=handler(std::string(id),std::string(key),value); !result) {
        (void)status.set(result.error().message); return result;
    }
    // A reentrant provider snapshot is authoritative.
    if (revision!=snapshotRevision_) return {};
    snapshot=snapshots_.find(id);
    if (snapshot!=snapshots_.end()) {
        spec=std::ranges::find_if(snapshot->second,[&](const auto &entry){return entry.id==key;});
        if (spec!=snapshot->second.end()) spec->value=value;
    }
    if (category.get()==id) {
        const auto rows=fields.get();
        for (const auto &field:rows) if (field->id==key) {
            (void)field->value.set(value);
            if (category.get()!=id) break;
            if (field->isChoice) {
                const auto choice=std::ranges::find(field->choiceKeys,value);
                if (choice!=field->choiceKeys.end()) (void)field->index.set(int(choice-field->choiceKeys.begin()));
            }
        }
    }
    if (auto message=categoryStatus_.find(id); message!=categoryStatus_.end()) (void)status.set(message->second);
    else (void)status.set("");
    return {};
}
void WorkspaceModel::sizeChanged(double w,double h,double maxPanel) {
    if (!std::isfinite(w)||!std::isfinite(h)||!std::isfinite(maxPanel)||w<0||h<0||w>8192||h>8192||maxPanel<=0) return;
    const auto side=std::max(1.0,std::min(maxPanel,w/3.0));
    (void)width.set(w); (void)height.set(h); (void)sidebarWidth.set(side); (void)detailWidth.set(std::max(1.0,w-side));
}
void Category::choose() {if (auto model=owner.lock()) (void)model->select(id);}
ii::core::Result<void> WorkspaceModel::requireCurrentField(const Field *field) const {
    if (auto valid=writable(); !valid) return valid;
    if (!field || field->category!=category.get() || field->projectionVersion_!=projectionVersion_ ||
        std::ranges::none_of(fields.get(),[&](const auto &item){return item.get()==field;}))
        return ii::core::fail(ii::core::ErrorCode::closed,"Preference field is no longer active");
    if (!field->editable.get()) return ii::core::fail(ii::core::ErrorCode::closed,"Preference is unavailable");
    return {};
}
ii::core::Result<void> Field::edit(std::string input) {
    if (auto model=owner.lock()) {
        if (auto current=model->requireCurrentField(this); !current) return current;
        return model->edit(category,id,std::move(input));
    }
    return ii::core::fail(ii::core::ErrorCode::closed,"Preferences workspace is closed");
}
ii::core::Result<void> Field::select(int selected) {
    if (!isChoice || selected<0 || std::size_t(selected)>=choiceKeys.size())
        return ii::core::fail(ii::core::ErrorCode::invalid_argument,"Unknown preference choice");
    const auto model=owner.lock();
    if (!model) return ii::core::fail(ii::core::ErrorCode::closed,"Preferences workspace is closed");
    if (auto current=model->requireCurrentField(this); !current) return current;
    if (choiceKeys[std::size_t(selected)]==value.get()) return {};
    return edit(choiceKeys[std::size_t(selected)]);
}
}
