#pragma once

#include <iiSDKCore>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <stop_token>

namespace dreamscapes::review {
// Borrowed immutable source and presentation clocks for one preview session.
// All file access, scheduling, device selection and ownership are injected by
// the caller. Timestamp fractions are positive and use source stream units.
struct ReviewAudioRequest final {
    std::uint64_t length=0;
    std::function<ii::core::Result<std::size_t>(std::uint64_t,std::span<std::uint8_t>)> read;
    std::uint32_t streamIndex=0,sampleRate=0,channels=0;
    std::int32_t audioNumerator=0,audioDenominator=0,videoNumerator=0,videoDenominator=0;
    std::int64_t firstAudioPts=0,firstVideoPts=0,positionMs=0;
    ii::runtime::Clock::time_point origin;
    std::function<ii::runtime::Clock::time_point()> now;
};
// The worker owns the output until close. A zero write means backpressure;
// other failures stop playback and are delivered to the owner thread.
class ReviewAudioOutput {
public:
    virtual ~ReviewAudioOutput()=default;
    [[nodiscard]] virtual ii::core::Result<void> open(std::uint32_t,std::uint32_t)=0;
    [[nodiscard]] virtual ii::core::Result<std::size_t> write(std::span<const float>)=0;
    virtual void close() noexcept=0;
};
using ReviewAudioOutputFactory=std::function<std::unique_ptr<ReviewAudioOutput>()>;
using ReviewAudioWait=std::function<void(std::chrono::milliseconds)>;
using ReviewAudioRunner=std::function<ii::core::Result<void>(const ReviewAudioRequest &,std::stop_token)>;

// Construct the native device adapter without opening a device. No system
// volume or mute state is changed. The caller owns the returned adapter.
[[nodiscard]] std::unique_ptr<ReviewAudioOutput> makeReviewAudioOutput();
// Decode and deliver bounded PCM blocks on the caller's worker. Seeks retain
// source timing, fill timestamp gaps with silence, and crop preroll. The
// source, clock, wait strategy and output factory must outlive this call.
[[nodiscard]] ii::core::Result<void> playReviewAudio(const ReviewAudioRequest &,std::stop_token,
    ReviewAudioOutputFactory,ReviewAudioWait);
}
