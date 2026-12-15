#include "NativeReviewVideoAudio.h"
#include <iiDeviceMultimedia>
#include <iiVisualCodec/VideoCodec.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <optional>
#include <thread>
#include <utility>
#include <vector>
#if defined(_WIN32)
#include <objbase.h>
#endif

namespace dreamscapes::review {
namespace {
using ii::core::ErrorCode;
namespace video=ii::visual::video;
namespace image=ii::visual::image;
class HardwareOutput final : public ReviewAudioOutput {
public:
    ii::core::Result<void> open(std::uint32_t rate,std::uint32_t channels) override {
        if (!ii::device::hardware_capabilities().audio)
            return ii::core::fail(ErrorCode::unsupported,"Audio output is unavailable on this platform");
        try {
            hardware_=std::make_unique<ii::device::Hardware>([](auto){});
            auto endpoint=hardware_->open_audio(ii::device::DeviceKind::audio_output,{},
                ii::device::AudioConfig{double(rate),channels,128,512});
            if (!endpoint) return ii::core::fail(ErrorCode::failed,"Cannot open the audio output device");
            endpoint_=*endpoint;return {};
        } catch (...) {return ii::core::fail(ErrorCode::failed,"Cannot open the audio output device",std::current_exception());}
    }
    ii::core::Result<std::size_t> write(std::span<const float> samples) override {
        if (!hardware_ || !endpoint_) return ii::core::fail(ErrorCode::closed,"Audio output is closed");
        auto result=hardware_->audio_write(*endpoint_,samples);
        if (!result) {
            if (result.error().code==ii::device::ErrorCode::would_block) return std::size_t{0};
            return ii::core::fail(ErrorCode::failed,"The audio output device stopped");
        }
        return *result;
    }
    void close() noexcept override {
        if (hardware_ && endpoint_) (void)hardware_->close(*endpoint_);
        endpoint_.reset();if (hardware_) (void)hardware_->close();hardware_.reset();
    }
    ~HardwareOutput() override {close();}
private:
    std::unique_ptr<ii::device::Hardware> hardware_;
    std::optional<ii::device::Endpoint> endpoint_;
};
}
std::unique_ptr<ReviewAudioOutput> makeReviewAudioOutput() {return std::make_unique<HardwareOutput>();}

ii::core::Result<void> playReviewAudio(const ReviewAudioRequest &request,std::stop_token stop,
    ReviewAudioOutputFactory factory,ReviewAudioWait wait) {
    if (!request.length || !request.read || !request.now || !factory || !wait || !request.sampleRate ||
        !request.channels || request.channels>2 || request.audioNumerator<=0 || request.audioDenominator<=0 ||
        request.videoNumerator<=0 || request.videoDenominator<=0 || request.positionMs<0)
        return ii::core::fail(ErrorCode::invalid_argument,"Invalid preview audio request");
    if (stop.stop_requested()) return {};
#if defined(_WIN32)
    const auto initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if (FAILED(initialized)) return ii::core::fail(ErrorCode::failed,"Audio output requires a multithreaded Windows worker");
    struct ComScope {~ComScope(){CoUninitialize();}} com;
#endif
    try {
        auto output=factory();if (!output) return ii::core::fail(ErrorCode::failed,"Audio output is unavailable");
        if (auto opened=output->open(request.sampleRate,request.channels);!opened) return opened;
        struct Close {ReviewAudioOutput *value;~Close(){value->close();}} closer{output.get()};
        const auto position=static_cast<long double>(request.positionMs)*request.sampleRate/1000;
        const auto elapsed=std::max(0.0L,std::chrono::duration<long double>(request.now()-request.origin).count());
        const auto effective=position+elapsed*request.sampleRate;
        if (!std::isfinite(effective) || effective>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
            return ii::core::fail(ErrorCode::out_of_range,"Preview audio time is unrepresentable");
        auto cursor=static_cast<std::int64_t>(std::ceil(effective));
        const auto audioTarget=(static_cast<long double>(request.firstVideoPts)*request.videoNumerator/request.videoDenominator+
            static_cast<long double>(cursor)/request.sampleRate)*request.audioDenominator/request.audioNumerator;
        std::optional<std::int64_t> seek;
        if (audioTarget>request.firstAudioPts) {
            if (!std::isfinite(audioTarget) || audioTarget>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
                return ii::core::fail(ErrorCode::out_of_range,"Preview audio seek is unrepresentable");
            seek=static_cast<std::int64_t>(std::floor(audioTarget));
        }
        video::StreamInput source{request.length,[&](std::uint64_t at,std::span<std::uint8_t> bytes)->image::Result<std::size_t> {
            auto result=request.read(at,bytes);
            if (!result) return std::unexpected(image::Error{image::ErrorCode::codec_failure,result.error().message});
            return *result;
        }};
        std::string outputError;std::vector<float> silence(1024*request.channels,0);
        auto write=[&](std::span<const float> samples) {
            std::size_t written=0;
            while (written<samples.size() && !stop.stop_requested()) {
                auto result=output->write(samples.subspan(written));
                if (!result) {outputError=result.error().message;return false;}
                if (*result>samples.size()-written || *result%request.channels) {
                    outputError="Audio output returned an invalid sample count";return false;
                }
                if (!*result) wait(std::chrono::milliseconds(5));else written+=*result;
            }
            return !stop.stop_requested();
        };
        auto decoded=video::decode_audio_stream(source,request.streamIndex,
            [&](const video::AudioStreamInfo &info,const video::AudioChunk &chunk)->image::Result<bool> {
                if (stop.stop_requested()) return false;
                if (info.sample_rate!=request.sampleRate || info.channels!=request.channels ||
                    info.time_base.numerator!=request.audioNumerator || info.time_base.denominator!=request.audioDenominator ||
                    chunk.samples.size()%request.channels)
                    return std::unexpected(image::Error{image::ErrorCode::invalid_input,"Preview audio format changed"});
                const auto seconds=static_cast<long double>(chunk.pts)*request.audioNumerator/request.audioDenominator-
                    static_cast<long double>(request.firstVideoPts)*request.videoNumerator/request.videoDenominator;
                const auto at=seconds*request.sampleRate;
                if (!std::isfinite(at) || at<=static_cast<long double>(std::numeric_limits<std::int64_t>::min()) ||
                    at>=static_cast<long double>(std::numeric_limits<std::int64_t>::max()))
                    return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Preview audio time is unrepresentable"});
                auto begin=static_cast<std::int64_t>(std::llround(at));
                const auto length=chunk.samples.size()/request.channels;
                if (length>std::size_t(std::numeric_limits<std::int64_t>::max()) ||
                    begin>std::numeric_limits<std::int64_t>::max()-static_cast<std::int64_t>(length))
                    return std::unexpected(image::Error{image::ErrorCode::limit_exceeded,"Preview audio range is unrepresentable"});
                const auto end=begin+static_cast<std::int64_t>(length);
                if (end<=cursor) return true;
                const auto tolerance=static_cast<std::int64_t>(std::ceil(
                    static_cast<long double>(request.audioNumerator)*request.sampleRate/request.audioDenominator));
                if (begin>cursor && begin-cursor<=tolerance) begin=cursor;
                while (begin>cursor && !stop.stop_requested()) {
                    const auto frames=std::min<std::int64_t>(begin-cursor,1024);
                    if (!write(std::span(silence).first(static_cast<std::size_t>(frames)*request.channels))) return false;
                    cursor+=frames;
                }
                const auto skipped=std::max<std::int64_t>(0,cursor-begin);
                if (skipped<static_cast<std::int64_t>(length)) {
                    if (!write(std::span(chunk.samples).subspan(static_cast<std::size_t>(skipped)*request.channels))) return false;
                    cursor=begin+static_cast<std::int64_t>(length);
                }
                return !stop.stop_requested();
            },seek,512ULL*1024*1024,[stop]{return stop.stop_requested();});
        if (!outputError.empty()) return ii::core::fail(ErrorCode::failed,std::move(outputError));
        if (!decoded) {
            if (stop.stop_requested() || decoded.error().code==image::ErrorCode::cancelled) return {};
            return ii::core::fail(ErrorCode::failed,decoded.error().message);
        }
        const auto duration=(static_cast<long double>(cursor)-position)/request.sampleRate;
        while (!stop.stop_requested() && std::chrono::duration<long double>(request.now()-request.origin).count()<duration)
            wait(std::chrono::milliseconds(5));
        return {};
    } catch (const std::exception &error) {return ii::core::fail(ErrorCode::failed,error.what());}
      catch (...) {return ii::core::fail(ErrorCode::failed,"Preview audio failed");}
}
}
