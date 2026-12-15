#pragma once

#include "NativeReviewMedia.h"
#include "NativeReviewVideoAudio.h"
#include <iiSDKCore>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace dreamscapes::review {
// One owner-thread playback session for a single explicitly supplied file.
// The injected worker performs bounded decoding; the event loop owns timers
// and delivery. Stopping or replacing a source invalidates delayed work.
class NativeReviewVideoPlayback final : public ReviewPlaybackPort,
        public std::enable_shared_from_this<NativeReviewVideoPlayback> {
  public:
    using Submit=std::function<bool(ii::runtime::Task)>;
    using Now=std::function<ii::runtime::Clock::time_point()>;
    // The weak sender tolerates event-loop retirement; no file is read until play.
    static std::shared_ptr<NativeReviewVideoPlayback> create(ii::runtime::EventLoop &,Submit,Now,ReviewAudioRunner={});
    static std::shared_ptr<NativeReviewVideoPlayback> create(ii::runtime::EventLoop::Sender,Submit,Now,ReviewAudioRunner={});
    ~NativeReviewVideoPlayback() override;
    void setEvents(Events) override;
    [[nodiscard]] ii::core::Result<void> load(std::string,std::uint64_t) override;
    [[nodiscard]] ii::core::Result<void> play() override;
    [[nodiscard]] ii::core::Result<void> pause() override;
    [[nodiscard]] ii::core::Result<void> replay() override;
    [[nodiscard]] ii::core::Result<void> stop() override;
    // Advances from the injected monotonic clock; exposed for deterministic tests.
    [[nodiscard]] ii::core::Result<void> advance();
    // Cancels the timer and worker; destruction never waits for worker completion.
    void close();
  private:
    struct Bridge;
    struct Decoded;
    NativeReviewVideoPlayback(ii::runtime::EventLoop::Sender,Submit,Now,ReviewAudioRunner);
    void start();
    [[nodiscard]] ii::core::Result<void> writable() const;
    // Probe and read at most the first two presentations on the injected
    // worker. The source identity is retained for subsequent range reads.
    [[nodiscard]] ii::core::Result<void> beginDecode();
    [[nodiscard]] ii::core::Result<void> beginPlayback();
    // Starts the source audio streams as one submitted group, using the same
    // playhead origin as video. Its owned threads finish after cancellation;
    // the shared worker remains available for other video frame requests.
    [[nodiscard]] ii::core::Result<void> beginAudio();
    // Requests one presentation at the absolute stream PTS. A pending read
    // is never duplicated; stop/replay revoke delivery without blocking.
    [[nodiscard]] ii::core::Result<void> requestFrame(std::int64_t);
    // Owner-thread completion; ignores stale source/request generations and
    // reports source or decoder errors instead of presenting missing pixels.
    void deliver();
    void emitState(ReviewPlaybackState,std::int64_t);
    void emitFrame(std::shared_ptr<const ii::gui::RasterImage>);
    [[nodiscard]] std::int64_t timeForPts(std::int64_t) const;
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    Submit submit_;
    Now now_;
    ReviewAudioRunner audioRunner_;
    std::shared_ptr<Bridge> bridge_;
    std::stop_source decodeStop_,frameStop_,audioStop_;
    ii::runtime::TaskToken signal_,timer_;
    std::shared_ptr<const Decoded> decoded_;
    Events events_;
    std::string source_;
    std::uint64_t generation_=0,serial_=0,frameRequest_=0,audioRequest_=0;
    std::int64_t position_=0,firstPosition_=0,currentPts_=0,currentDuration_=0,duration_=0;
    std::optional<std::int64_t> nextPts_;
    ii::runtime::Clock::time_point origin_;
    bool active_=true,loading_=false,wantsPlay_=false,playing_=false,ended_=false;
    bool framePending_=false,currentIsLast_=false;
};
} // namespace dreamscapes::review
