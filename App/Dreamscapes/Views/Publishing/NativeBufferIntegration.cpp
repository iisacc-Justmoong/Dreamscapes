#include "NativeBufferIntegration.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <utility>

namespace dreamscapes::publishing {
namespace {
using ii::core::ErrorCode;
std::int64_t now() {return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
// A refresh token may have been consumed even if the network response is lost.
// Invalidate its saved copy first; a crash or failed save requires fresh consent.
ii::core::Result<BufferGrant> fresh(BufferClientConfig config,BufferGrant grant,iiSocialIntegration::Transport &transport,
                                   const BufferIntegration::Write &write) {
    if (grant.expiresAt>now()+30) return grant;
    if (!write || !write("buffer","{}")) return ii::core::fail(ErrorCode::failed,"Cannot protect Buffer token renewal");
    auto renewed=refreshBufferAuthorization(config,grant,transport,now());
    if (!renewed) return ii::core::fail(ErrorCode::failed,"Buffer renewal failed; reconnect the account");
    auto bytes=encodeBufferGrant(*renewed);
    if (!bytes || !write("buffer",*bytes)) return ii::core::fail(ErrorCode::failed,"Cannot save renewed Buffer authorization; reconnect");
    return renewed;
}
}
BufferIntegration::BufferIntegration(ii::runtime::EventLoop &loop,Submit submit,std::shared_ptr<preferences::WorkspaceModel> prefs,
    std::shared_ptr<WorkspaceModel> workspace,Read read,Write write,Open open,BufferClientConfig config,
    std::shared_ptr<iiSocialIntegration::Transport> transport)
    :sender_(loop.sender()),submit_(std::move(submit)),preferences_(std::move(prefs)),workspace_(std::move(workspace)),
     read_(std::move(read)),write_(std::move(write)),open_(std::move(open)),config_(std::move(config)),transport_(std::move(transport)) {
    if (!transport_) transport_=std::make_shared<iiSocialIntegration::CurlTransport>();
}
std::shared_ptr<BufferIntegration> BufferIntegration::create(ii::runtime::EventLoop &loop,Submit submit,
    std::shared_ptr<preferences::WorkspaceModel> prefs,std::shared_ptr<WorkspaceModel> workspace,Read read,Write write,Open open,
    BufferClientConfig config,std::shared_ptr<iiSocialIntegration::Transport> transport) {
    auto result=std::shared_ptr<BufferIntegration>(new BufferIntegration(loop,std::move(submit),std::move(prefs),std::move(workspace),
        std::move(read),std::move(write),std::move(open),std::move(config),std::move(transport)));
    result->start();return result;
}
BufferIntegration::~BufferIntegration() {if (owner_==std::this_thread::get_id()) close();}
void BufferIntegration::start() {
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();
    if (auto prefs=preferences_.lock()) prefs->setBufferHandlers(
        [weak]()->ii::core::Result<void>{if (auto self=weak.lock()) return self->begin();return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak](std::string callback)->ii::core::Result<void>{if (auto self=weak.lock()) return self->finish(std::move(callback));return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak]()->ii::core::Result<void>{if (auto self=weak.lock()) return self->organizations();return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak](int index)->ii::core::Result<void>{if (auto self=weak.lock()) return self->chooseOrganization(index);return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak](int index)->ii::core::Result<void>{if (auto self=weak.lock()) return self->chooseChannel(index);return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak]()->ii::core::Result<void>{if (auto self=weak.lock()) return self->acknowledge();return ii::core::fail(ErrorCode::closed,"Buffer is closed");},
        [weak]()->ii::core::Result<void>{if (auto self=weak.lock()) return self->disconnect();return ii::core::fail(ErrorCode::closed,"Buffer is closed");});
    if (auto workspace=workspace_.lock()) workspace->setBufferPublishHandler(
        [weak](std::string platform,auto plan,auto lease)->ii::core::Result<void> {
            if (auto self=weak.lock()) return self->submitPost(std::move(platform),std::move(plan),std::move(lease));
            return ii::core::fail(ErrorCode::closed,"Buffer is closed");});
    if (!read_ || !write_ || !submit_) {status("Protected local Buffer storage is unavailable",false);return;}
    status("Loading Buffer connection…",true);const auto generation=++generation_;const auto sender=sender_;const auto read=read_;
    bool accepted=false;
    try {accepted=submit_([weak,generation,sender,read] {
        auto saved=read("buffer");auto marker=read("buffer-pending");
        auto grant=saved.status==iisacc::accounts::native::SecretResult::Status::found?decodeBufferGrant(saved.bytes):std::nullopt;
        const bool uncertain=marker.status==iisacc::accounts::native::SecretResult::Status::error ||
            (marker.status==iisacc::accounts::native::SecretResult::Status::found && !marker.bytes.empty());
        (void)sender.post([weak,generation,grant=std::move(grant),uncertain]() mutable {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            self->grant_=std::move(grant);self->unknown_=uncertain;
            self->status(uncertain?"Check the Buffer queue before another submission":self->grant_?"Buffer connected · refresh organizations":"Not connected",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) status("Buffer worker is unavailable",false);
}
void BufferIntegration::status(std::string message,bool busy) {
    message_=std::move(message);busy_=busy;
    if (auto prefs=preferences_.lock()) prefs->setBufferStatus(message_,busy_);
    project();
}
void BufferIntegration::project() {
    if (auto workspace=workspace_.lock()) {
        const auto found=std::ranges::find_if(channels_,[this](const auto &item){return item.id==channelId_;});
        const bool available=active_ && !busy_ && !unknown_ && grant_ && found!=channels_.end() && !found->locked &&
            !found->disconnected && !found->queuePaused && config_.nativeUploadApproved;
        auto message=message_;
        if (grant_ && !channelId_.empty() && !config_.nativeUploadApproved)
            message="Buffer media upload awaits provider confirmation";
        const auto platform=found==channels_.end()?std::string{}:std::string(bufferPlatform(found->service));
        workspace->setBufferAvailability(available,std::move(message),platform);
    }
}
ii::core::Result<void> BufferIntegration::begin() {
    if (!active_||busy_||!write_||!open_) return ii::core::fail(ErrorCode::unsupported,"Buffer connection is unavailable");
    if (!config_.callbackReady) return ii::core::fail(ErrorCode::unsupported,"The Buffer callback is not deployed and verified yet");
    auto pending=beginBufferAuthorization(config_);if (!pending) return std::unexpected(pending.error());
    auto opened=open_(pending->url);if (!opened) return ii::core::fail(ErrorCode::failed,"Cannot open Buffer authorization");
    pending_=std::move(*pending);status("Approve Buffer access, then paste the complete callback URL",false);return {};
}
ii::core::Result<void> BufferIntegration::finish(std::string callback) {
    if (!active_||busy_||!pending_||!submit_) return ii::core::fail(ErrorCode::unsupported,"Start Buffer authorization first");
    if (!matchingOAuthCode(pending_->config.redirectUri,pending_->state,callback))
        return ii::core::fail(ErrorCode::invalid_argument,"Buffer callback or authorization state does not match");
    auto pending=std::move(*pending_);pending_.reset();const auto generation=++generation_;const auto sender=sender_;const auto transport=transport_;const auto write=write_;
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();status("Completing Buffer authorization…",true);bool accepted=false;
    try {accepted=submit_([weak,generation,sender,transport,write,pending=std::move(pending),callback=std::move(callback)] {
        auto result=exchangeBufferAuthorization(pending,callback,*transport,now());
        if (result) {auto bytes=encodeBufferGrant(*result);if (!bytes || !write("buffer",*bytes))
            result=ii::core::fail(ErrorCode::failed,"Cannot save Buffer authorization in protected local storage");}
        (void)sender.post([weak,generation,result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            if (!result) {self->status(result.error().message,false);return;}
            self->grant_=std::move(*result);self->organizationId_.clear();self->channelId_.clear();self->organizations_.clear();self->channels_.clear();
            self->status("Buffer connected · loading organizations",false);(void)self->organizations();
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {status("Buffer worker is unavailable; start again",false);return ii::core::fail(ErrorCode::failed,"Buffer worker is unavailable");}return {};
}
ii::core::Result<void> BufferIntegration::organizations() {
    if (!active_||busy_||!grant_||!submit_) return ii::core::fail(ErrorCode::unsupported,"Connect Buffer first");
    const auto grant=*grant_;const auto config=config_;const auto generation=++generation_;const auto sender=sender_;const auto transport=transport_;const auto write=write_;
    organizationId_.clear();channelId_.clear();organizations_.clear();channels_.clear();
    if (auto prefs=preferences_.lock()) prefs->setBufferOrganizations({});
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();status("Loading Buffer organizations…",true);bool accepted=false;
    try {accepted=submit_([weak,grant,config,generation,sender,transport,write] {
        auto freshGrant=fresh(config,grant,*transport,write);
        auto result=freshGrant?bufferOrganizations(*freshGrant,*transport):ii::core::Result<std::vector<BufferOrganization>>(std::unexpected(freshGrant.error()));
        (void)sender.post([weak,generation,freshGrant=std::move(freshGrant),result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            if (!freshGrant) {self->grant_.reset();self->status(freshGrant.error().message,false);return;}
            self->grant_=std::move(*freshGrant);
            if (!result) {self->status(result.error().message,false);return;}
            self->organizations_=std::move(*result);std::vector<std::string> names;
            for (const auto &item:self->organizations_) names.push_back(item.name+" · "+item.id);
            if (auto prefs=self->preferences_.lock()) prefs->setBufferOrganizations(std::move(names));
            self->status(self->organizations_.empty()?"No Buffer organizations found":"Choose a Buffer organization",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {status("Buffer worker is unavailable",false);return ii::core::fail(ErrorCode::failed,"Buffer worker is unavailable");}return {};
}
ii::core::Result<void> BufferIntegration::chooseOrganization(int index) {
    if (!active_||busy_||!grant_||index<0||static_cast<std::size_t>(index)>=organizations_.size())
        return ii::core::fail(ErrorCode::invalid_argument,"Choose a Buffer organization");
    organizationId_=organizations_[static_cast<std::size_t>(index)].id;channelId_.clear();channels_.clear();
    const auto grant=*grant_;const auto config=config_;const auto org=organizationId_;const auto generation=++generation_;const auto sender=sender_;const auto transport=transport_;const auto write=write_;
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();status("Loading Buffer channels…",true);bool accepted=false;
    try {accepted=submit_([weak,grant,config,org,generation,sender,transport,write] {
        auto freshGrant=fresh(config,grant,*transport,write);
        auto result=freshGrant?bufferChannels(*freshGrant,org,*transport):ii::core::Result<std::vector<BufferChannel>>(std::unexpected(freshGrant.error()));
        (void)sender.post([weak,generation,freshGrant=std::move(freshGrant),result=std::move(result)]() mutable {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            if (!freshGrant) {self->grant_.reset();self->status(freshGrant.error().message,false);return;}
            self->grant_=std::move(*freshGrant);
            if (!result) {self->status(result.error().message,false);return;}
            self->channels_=std::move(*result);std::vector<std::string> names;
            for (const auto &item:self->channels_) names.push_back(item.name+" · "+item.service+" · "+item.id+
                (item.locked?" · locked":item.disconnected?" · disconnected":item.queuePaused?" · queue paused":""));
            if (auto prefs=self->preferences_.lock()) prefs->setBufferChannels(std::move(names));
            self->status(self->channels_.empty()?"No channels in this Buffer organization":"Choose a Buffer channel",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {status("Buffer worker is unavailable",false);return ii::core::fail(ErrorCode::failed,"Buffer worker is unavailable");}return {};
}
ii::core::Result<void> BufferIntegration::chooseChannel(int index) {
    if (!active_||busy_||index<0||static_cast<std::size_t>(index)>=channels_.size())
        return ii::core::fail(ErrorCode::invalid_argument,"Choose a Buffer channel");
    const auto &channel=channels_[static_cast<std::size_t>(index)];channelId_=channel.id;
    const bool needsReminder=(channel.service=="instagram"&&channel.type=="profile")||(channel.service=="facebook"&&channel.type=="group");
    if (auto prefs=preferences_.lock()) (void)prefs->bufferDeliveryIndex.set(needsReminder||channel.defaultToReminders?1:0);
    status(channel.locked?"This Buffer channel is locked":channel.disconnected?"Reconnect this channel in Buffer":
        channel.queuePaused?"Resume this channel queue in Buffer":needsReminder?"This channel requires a mobile notification and manual publication":
        "Buffer channel selected · choose the delivery method",false);return {};
}
ii::core::Result<void> BufferIntegration::acknowledge() {
    if (!active_||busy_||!unknown_||!write_) return ii::core::fail(ErrorCode::unsupported,"No uncertain Buffer submission needs confirmation");
    if (!write_("buffer-pending","")) return ii::core::fail(ErrorCode::failed,"Cannot save the queue confirmation");
    unknown_=false;status("Buffer queue checked · submission can be retried",false);return {};
}
ii::core::Result<void> BufferIntegration::disconnect() {
    if (!active_||busy_||!write_||!submit_) return ii::core::fail(ErrorCode::unsupported,"Buffer account is unavailable");
    const auto generation=++generation_;const auto sender=sender_;const auto write=write_;
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();status("Removing the local Buffer connection…",true);bool accepted=false;
    try {accepted=submit_([weak,generation,sender,write] {
        const bool saved=write("buffer","");
        (void)sender.post([weak,generation,saved] {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            if (!saved) {self->status("Cannot remove the local Buffer connection",false);return;}
            self->grant_.reset();self->pending_.reset();self->organizations_.clear();self->channels_.clear();
            self->organizationId_.clear();self->channelId_.clear();
            if (auto prefs=self->preferences_.lock()) prefs->setBufferOrganizations({});
            self->status("Disconnected on this device · revoke access in Buffer if needed",false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {status("Buffer worker is unavailable",false);return ii::core::fail(ErrorCode::failed,"Buffer worker is unavailable");}return {};
}
ii::core::Result<void> BufferIntegration::submitPost(std::string platform,iiSocialIntegration::PublicationPlan plan,std::shared_ptr<const void> lease) {
    if (!active_||busy_||unknown_||!grant_||!config_.nativeUploadApproved||!lease)
        return ii::core::fail(ErrorCode::unsupported,"Buffer queue submission is unavailable");
    const auto found=std::ranges::find_if(channels_,[this](const auto &item){return item.id==channelId_;});
    if (found==channels_.end() || bufferPlatform(found->service)!=platform || iiSocialIntegration::platform(platform)!=plan.platform)
        return ii::core::fail(ErrorCode::invalid_argument,"The selected Buffer channel must match the reviewed platform");
    if (!bufferPlanSupported(plan))
        return ii::core::fail(ErrorCode::unsupported,"Review an unscheduled post or supported reply thread before sending to Buffer");
    if (platform=="pinterest" || platform=="youtube")
        return ii::core::fail(ErrorCode::unsupported,"This Buffer channel requires additional destination settings that are not implemented");
    const bool aiAssisted=plan.posts.front().post.madeWithAi;
    std::vector<std::string> captions;captions.reserve(plan.posts.size());
    for (const auto &item:plan.posts) {
        const auto &post=item.post;
        if (post.visibility!="public" || !post.contentWarning.empty() || post.sensitive || !post.replyControl.empty() ||
            !post.language.empty() || !post.replyToId.empty() || !post.coverImageUrl.empty() || post.madeWithAi!=aiAssisted)
            return ii::core::fail(ErrorCode::unsupported,"These destination options cannot yet be preserved through Buffer");
        if (std::ranges::any_of(post.media,[](const auto &media){return media.kind!=iiSocialIntegration::MediaKind::Image||media.localFile.empty();}))
            return ii::core::fail(ErrorCode::unsupported,"Only local still images can currently be sent to Buffer");
        iiSocialIntegration::PublicationPlan single;single.posts.push_back(item);
        captions.push_back(manualPublishingCaption(single).value_or(std::string{}));
    }
    auto prefs=preferences_.lock();const bool notification=prefs && prefs->bufferDeliveryIndex.get()==1;
    const auto grant=*grant_;const auto config=config_;const auto channel=*found;const auto org=organizationId_;
    const auto generation=++generation_;const auto sender=sender_;const auto transport=transport_;const auto write=write_;
    const std::weak_ptr<BufferIntegration> weak=shared_from_this();status("Sending reviewed media to Buffer…",true);bool accepted=false;
    try {accepted=submit_([weak,grant,config,channel,org,generation,sender,transport,write,notification,aiAssisted,
                           captions=std::move(captions),posts=std::move(plan.posts),lease=std::move(lease)] {
        (void)lease;auto freshGrant=fresh(config,grant,*transport,write);
        BufferQueueResult outcome{false,false,{}, {},"Buffer authorization is unavailable"};
        if (freshGrant) {
            auto current=bufferChannels(*freshGrant,org,*transport);
            if (!current) outcome.message=current.error().message;
            else if (const auto selected=std::ranges::find_if(*current,[&](const auto &item){return item.id==channel.id;});selected==current->end())
                outcome.message="The selected Buffer channel is no longer available";
            else if (selected->service!=channel.service || selected->locked||selected->disconnected||selected->queuePaused)
                outcome.message="The Buffer channel changed, is locked, disconnected or paused";
            else {
                std::vector<BufferThreadPost> prepared;prepared.reserve(posts.size());bool failed=false;
                const bool needsReminder=(selected->service=="instagram"&&selected->type=="profile") ||
                    (selected->service=="facebook"&&selected->type=="group");
                if ((needsReminder&&!notification) || (notification&&!selected->hasDevice) ||
                    (notification&&!needsReminder&&selected->service!="instagram"&&selected->service!="tiktok"&&selected->service!="youtube")) {
                    outcome.message="Check Buffer delivery mode and mobile notification device";failed=true;
                }
                // Validate the whole group before creating the first hosted asset.
                for (const auto &post:posts) for (const auto &media:post.post.media) {
                    std::error_code ec;const auto size=std::filesystem::file_size(media.localFile,ec);
                    auto ext=media.localFile.extension().string();
                    std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
                    if (ec||size==0||size>10ULL*1024*1024 ||
                        (ext!=".png"&&ext!=".jpg"&&ext!=".jpeg"&&ext!=".webp")) {
                        outcome.message="Every Buffer image must be a supported file under 10 MiB";failed=true;break;
                    }
                }
                for (std::size_t i=0;i<posts.size() && !failed;++i) {
                    BufferThreadPost part{captions[i],{}};
                    for (const auto &media:posts[i].post.media) {
                        auto uploaded=bufferUploadImage(config,*freshGrant,org,media.localFile,*transport);
                        if (!uploaded) {outcome.message=uploaded.error().message;failed=true;break;}
                        uploaded->altText=media.altText;part.assets.push_back(std::move(*uploaded));
                    }
                    if (!failed) prepared.push_back(std::move(part));
                }
                if (!failed) {
                    if (!write("buffer-pending","pending")) outcome.message="Cannot protect against duplicate Buffer submissions";
                    else {
                        outcome=bufferQueuePosts(*freshGrant,*selected,prepared,notification,aiAssisted,*transport);
                        if (!outcome.unknown && !write("buffer-pending","")) {
                            outcome.unknown=true;outcome.message="Check the Buffer queue before another submission";
                        }
                    }
                }
            }
        } else outcome.message=freshGrant.error().message;
        (void)sender.post([weak,generation,freshGrant=std::move(freshGrant),outcome=std::move(outcome)]() mutable {
            auto self=weak.lock();if (!self||!self->active_||self->generation_!=generation) return;
            if (freshGrant) self->grant_=std::move(*freshGrant);else self->grant_.reset();
            self->unknown_=outcome.unknown;
            auto message=outcome.message;if (outcome.accepted && !outcome.postId.empty()) message+=" · ID "+outcome.postId;
            self->status(std::move(message),false);
        });
    });} catch (...) {accepted=false;}
    if (!accepted) {status("Buffer worker is unavailable",false);return ii::core::fail(ErrorCode::failed,"Buffer worker is unavailable");}return {};
}
void BufferIntegration::close() {
    if (!active_||owner_!=std::this_thread::get_id()) return;active_=false;++generation_;pending_.reset();grant_.reset();
    if (auto prefs=preferences_.lock()) prefs->setBufferHandlers({},{},{},{},{},{},{});
    if (auto workspace=workspace_.lock()) {workspace->setBufferPublishHandler({});workspace->setBufferAvailability(false,{});}
}
}
