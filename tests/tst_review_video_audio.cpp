#include "Dreamscapes/Views/Result/NativeReviewVideoAudio.h"
#include <iiVisualCodec/VideoCodec.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace video=ii::visual::video;
namespace image=ii::visual::image;
using namespace dreamscapes::review;
namespace {
void check(bool value,const char *message){if(!value)throw std::runtime_error(message);}
struct OutputState {
    std::vector<float> samples;
    ii::runtime::Clock::time_point now;
    bool closed=false,backpressure=true;
};
class Output final : public ReviewAudioOutput {
public:
    explicit Output(std::shared_ptr<OutputState> state):state_(std::move(state)) {}
    ii::core::Result<void> open(std::uint32_t rate,std::uint32_t channels) override {
        if(rate!=48000 || channels!=2)return ii::core::fail(ii::core::ErrorCode::failed,"invalid output format");return {};
    }
    ii::core::Result<std::size_t> write(std::span<const float> samples) override {
        if(state_->backpressure){state_->backpressure=false;return std::size_t{0};}
        const auto count=std::min<std::size_t>(samples.size(),512);
        state_->samples.insert(state_->samples.end(),samples.begin(),samples.begin()+count);
        state_->now+=std::chrono::duration_cast<ii::runtime::Clock::duration>(std::chrono::duration<double>(double(count/2)/48000));
        return count;
    }
    void close() noexcept override {state_->closed=true;}
private:std::shared_ptr<OutputState> state_;
};
}
int main() try {
    std::vector<std::uint8_t> bytes;std::size_t offset=0;
    video::StreamOutput sink{
        [&](std::span<const std::uint8_t> input)->image::Result<void>{
            if(offset+input.size()>bytes.size())bytes.resize(offset+input.size());
            std::copy(input.begin(),input.end(),bytes.begin()+offset);offset+=input.size();return {};
        },[&](std::uint64_t position)->image::Result<void>{offset=static_cast<std::size_t>(position);return {};}};
    video::EncodeOptions options;options.container=video::Container::mp4;options.codec=video::Codec::mpeg4;options.time_base={1,10};
    video::StreamAudio audio{48000,2,28800,192000,[](std::uint64_t first,std::span<float> output)->video::Result<void>{
        for(std::size_t i=0;i<output.size()/2;++i) {
            const auto amplitude=first+i<14400?.1F:.6F;
            const auto value=amplitude*std::sin(float(first+i)*.04F);output[2*i]=value;output[2*i+1]=value;
        }return {};
    }};
    auto encoded=video::encode_sequence_stream(16,16,6,[](std::size_t)->image::Result<image::Image>{
        return image::Image{16,16,std::vector<std::uint8_t>(16*16*4,255)};
    },sink,audio,options);
    check(bool(encoded),"Cannot generate review audio fixture");
    video::StreamInput input{bytes.size(),[&](std::uint64_t start,std::span<std::uint8_t> out)->image::Result<std::size_t>{
        const auto count=std::min<std::size_t>(out.size(),bytes.size()-start);
        std::copy_n(bytes.begin()+start,count,out.begin());return count;
    }};
    auto inspected=video::inspect_stream(input);check(bool(inspected) && inspected->audio_indices.size()==1,"Missing fixture audio");
    std::optional<video::AudioStreamInfo> info;std::int64_t firstPts=0;
    auto probe=video::decode_audio_stream(input,inspected->audio_indices[0],
        [&](const video::AudioStreamInfo &value,const video::AudioChunk &chunk)->image::Result<bool>{info=value;firstPts=chunk.pts;return false;});
    check(bool(probe) && bool(info),"Cannot inspect fixture audio");
    auto state=std::make_shared<OutputState>();state->now=ii::runtime::Clock::now();const auto origin=state->now;
    ReviewAudioRequest request{bytes.size(),[&](std::uint64_t start,std::span<std::uint8_t> out)->ii::core::Result<std::size_t>{
        const auto count=std::min<std::size_t>(out.size(),bytes.size()-start);
        std::copy_n(bytes.begin()+start,count,out.begin());return count;
    },inspected->audio_indices[0],info->sample_rate,info->channels,info->time_base.numerator,info->time_base.denominator,
      inspected->display.video.time_base.numerator,inspected->display.video.time_base.denominator,firstPts,0,350,origin,[state]{return state->now;}};
    const auto wait=[state](auto delay){state->now+=delay;};
    auto played=playReviewAudio(request,{},[state]{return std::make_unique<Output>(state);},wait);
    if(!played)std::cerr<<played.error().message<<'\n';
    check(bool(played) && state->closed && state->samples.size()>1000 &&
          std::ranges::any_of(state->samples,[](float value){return std::abs(value)>.35F;}),
          "Preview audio failed to seek, stream or close its output");
    std::stop_source canceled;canceled.request_stop();bool opened=false;
    auto stopped=playReviewAudio(request,canceled.get_token(),[&]{opened=true;return std::make_unique<Output>(state);},wait);
    check(bool(stopped) && !opened,"Canceled preview opened an audio device");
} catch(const std::exception &error) {std::cerr<<error.what()<<'\n';return 1;}
