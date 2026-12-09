#pragma once

#include "NativeReviewMedia.h"
#include <iiSDKCore>
#include <functional>
#include <memory>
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
    static std::shared_ptr<NativeReviewVideoPlayback> create(ii::runtime::EventLoop &,Submit,Now);
    static std::shared_ptr<NativeReviewVideoPlayback> create(ii::runtime::EventLoop::Sender,Submit,Now);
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
    NativeReviewVideoPlayback(ii::runtime::EventLoop::Sender,Submit,Now);
    void start();
    [[nodiscard]] ii::core::Result<void> writable() const;
    [[nodiscard]] ii::core::Result<void> beginDecode();
    [[nodiscard]] ii::core::Result<void> beginPlayback();
    void deliver();
    void emitState(ReviewPlaybackState,std::int64_t);
    void emitFrame(std::size_t);
    [[nodiscard]] std::int64_t frameTime(std::size_t) const;
    const std::thread::id owner_=std::this_thread::get_id();
    ii::runtime::EventLoop::Sender sender_;
    Submit submit_;
    Now now_;
    std::shared_ptr<Bridge> bridge_;
    std::stop_source decodeStop_;
    ii::runtime::TaskToken signal_,timer_;
    std::shared_ptr<const Decoded> decoded_;
    Events events_;
    std::string source_;
    std::uint64_t generation_=0,serial_=0;
    std::size_t frame_=0,first_=0;
    ii::runtime::Clock::time_point origin_;
    bool active_=true,loading_=false,wantsPlay_=false,playing_=false,ended_=false;
};
} // namespace dreamscapes::review
