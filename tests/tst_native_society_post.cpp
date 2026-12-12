#include "Dreamscapes/Views/Community/NativeSocietyPost.h"
#include "iiGUI/WidgetState.h"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char *message) {if (!ok) throw std::runtime_error(message);}
void good(ii::core::Result<void> result) {if (!result) throw std::runtime_error(result.error().message);}
template<class T> T take(ii::core::Result<T> result) {
    if (!result) throw std::runtime_error(result.error().message);return std::move(*result);
}
}
int main() {
    try {
        using namespace dreamscapes;
        auto document=native::DocumentSession::create();
        auto model=community::WorkspaceModel::create(document);
        check(!model->canPublish.get() && !model->publish() && !model->canSaveDraft.get(),
              "unconnected Society community appeared to publish or save");
        iiSharedCanvas::Document canvas;canvas.extent={8,8};
        canvas.publicationMetadata=iiSharedCanvas::PublicationMetadata{.title="Existing draft"};
        canvas.publicationMetadata->settings["publish.destination.x.title"]=std::string("Existing user data");
        good(document->attach(canvas,"Society draft.iisc"));
        good(model->editTitle("New title"));good(model->editDescription("New description"));
        check(document->publicationTitle.get()=="New title" && document->publicationDescription.get()=="New description" &&
              std::get<std::string>(document->document()->publicationMetadata->settings.at("publish.destination.x.title"))=="Existing user data",
              "Society draft editing lost existing document metadata");
        int saves=0;model->setDraftSaveHandler([&]()->ii::core::Result<void>{++saves;return {};});
        model->setDraftSaveAvailable(true);check(model->canSaveDraft.get(),"draft save did not follow the file service");
        good(model->saveDraft());check(saves==1,"draft save did not reach the file service");
        good(document->setReadOnly(true));
        check(!model->canSaveDraft.get() && !model->saveDraft() && saves==1,"view-only document saved a draft");
        auto state=std::make_shared<ii::gui::detail::WidgetState>([](ii::runtime::Task task){task();});
        auto host=take(state->content_host({},"society",{1000,700}));
        good(host.set_content([&](ii::gui::WidgetBuilder &builder){return community::buildWorkspace(builder,{},model);}));
        (void)take(state->drawing_snapshot({1000,700}));
        bool status=false,button=false,oldControl=false,titleDisabled=false;
        for (const auto &node:take(state->snapshots())) {
            if (node.id.ends_with("/societyCommunityStatus")) status=node.text.find("not connected")!=std::string::npos;
            if (node.id.ends_with("/societyPublish")) button=!node.enabled;
            if (node.text_input && node.accessibility_name=="Title") titleDisabled=!node.enabled;
            if (node.id.ends_with("/publishToBuffer") || node.id.ends_with("/publishStepTargets") ||
                node.id.ends_with("/publishAction")) oldControl=true;
        }
        check(status && button && !oldControl,"Society draft exposed a non-Society publishing action");
        check(titleDisabled,"view-only document exposed an editable Society title");
        good(document->setReadOnly(false));
        (void)take(state->drawing_snapshot({1000,700}));
        bool titleEnabled=false;
        for (const auto &node:take(state->snapshots()))
            if (node.text_input && node.accessibility_name=="Title") titleEnabled=node.enabled;
        check(titleEnabled,"restoring write access did not re-enable the Society title");
        state->close();return 0;
    } catch (const std::exception &error) {std::cerr << error.what() << '\n';return 1;}
}
