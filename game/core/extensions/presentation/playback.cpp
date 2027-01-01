#include "core/extensions/presentation/playback.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pal4::presentation {
namespace {
std::string Normalize(std::string_view text){
    std::string result;
    bool space=false;
    for(char c:text){
        if(c==' ' || c=='\r' || c=='\n' || c=='\t'){space=!result.empty();continue;}
        if(space)result+=' ';
        result+=c;space=false;
    }
    return result;
}
bool Newer(std::uint64_t gen,std::uint64_t op,std::uint64_t oldGen,std::uint64_t oldOp){
    return gen && op && (gen>oldGen || (gen==oldGen && op>oldOp));
}
}
void Speech::Add(Voice voice){
    voice.text=Normalize(voice.text);
    if(voice.owner.empty() || voice.quest.empty() || voice.speaker.empty() || voice.language.empty() ||
       (voice.id.empty() && voice.text.empty()) || voice.asset.empty())
        throw std::invalid_argument("incomplete voice binding");
    for(const auto& item:voices_){
        if(voice.quest==item.quest && voice.speaker==item.speaker && voice.language==item.language &&
           voice.id==item.id && (!voice.id.empty() || voice.text==item.text) && voice.priority==item.priority)
            throw std::invalid_argument("unresolved voice priority conflict");
    }
    voices_.push_back(std::move(voice));
}
std::optional<Voice> Speech::Resolve(const Line& line) const {
    const auto words=line.id.empty()?Normalize(line.text):std::string{};
    const Voice* selected=nullptr;
    for(const auto& voice:voices_){
        if(voice.quest!=line.quest || voice.speaker!=line.speaker || voice.language!=line.language ||
           voice.id!=line.id || (line.id.empty() && voice.text!=words))continue;
        if(!selected || selected->priority<voice.priority)selected=&voice;
    }
    if(selected)return *selected;
    return {};
}
void Speech::Cancel(const Stop& stop){
    if(!active_)return;
    const auto old=std::exchange(active_,std::nullopt);
    stop(*old);
}
bool Speech::Speak(const Line& line,const Start& start,const Stop& stop){
    if(!Newer(line.generation,line.operation,generation_,operation_))return false;
    generation_=line.generation;operation_=line.operation;
    Cancel(stop);
    const auto voice=Resolve(line);
    if(!voice)return false;
    ActiveVoice next{generation_,operation_,voice->owner,voice->asset};
    if(!start(next))return false;
    active_=std::move(next);
    return true;
}
bool Speech::Complete(std::uint64_t generation,std::uint64_t operation){
    if(!active_ || generation!=generation_ || operation!=operation_)return false;
    active_.reset();
    return true;
}

PlaybackPlan ChooseDecoder(const Clip& clip,const Capabilities& available){
    if(!clip.bytes || clip.bytes>available.maxStreamBytes)return {Decoder::unavailable,"stream.size"};
    const auto supports=[&](const auto& values){return std::find(values.begin(),values.end(),clip.codec)!=values.end();};
    if(supports(available.hardware))return {Decoder::hardware,{}};
    if(clip.requireHardware)return {Decoder::unavailable,"decoder.hardware_required"};
    if(supports(available.software))return {Decoder::software,"decoder.hardware_unavailable"};
    return {Decoder::unavailable,"decoder.codec_unsupported"};
}
StreamWindow::StreamWindow(std::uint64_t size,ReadAt read):size_(size),read_(std::move(read)){
    if(!read_)throw std::invalid_argument("missing stream provider");
}
bool StreamWindow::Seek(std::uint64_t position) noexcept {
    if(position>size_ || cancelled_)return false;
    position_=position;
    return true;
}
std::size_t StreamWindow::Read(std::span<std::uint8_t> bytes){
    if(cancelled_)throw std::runtime_error("stream cancelled");
    const auto count=std::min<std::uint64_t>({65536u,bytes.size(),size_-position_});
    if(!count)return 0;
    const auto read=read_(position_,bytes.first(static_cast<std::size_t>(count)));
    if(!read || read>count)throw std::runtime_error("truncated or invalid stream");
    position_+=read;
    return read;
}
bool Playback::Begin(std::uint64_t generation,std::uint64_t operation){
    if(active_ || !Newer(generation,operation,generation_,operation_))return false;
    generation_=generation;operation_=operation;
    active_=true;started_=false;
    return true;
}
bool Playback::Started(std::uint64_t generation,std::uint64_t operation){
    if(!active_ || started_ || generation!=generation_ || operation!=operation_)return false;
    started_=true;
    return true;
}
std::optional<MovieReceipt> Playback::Finish(std::uint64_t generation,std::uint64_t operation,End end,std::string detail){
    if(!active_ || generation!=generation_ || operation!=operation_)return {};
    active_=started_=false;
    return MovieReceipt{generation,operation,end,std::move(detail)};
}
Sync Playback::Synchronize(double pts,double audio) const {
    if(!active_ || !started_ || !std::isfinite(pts) || !std::isfinite(audio) || pts<0 || audio<0)
        throw std::invalid_argument("movie clock unavailable");
    const auto delta=pts-audio;
    if(delta>.04)return Sync::wait;
    if(delta<-.10)return Sync::drop;
    return Sync::present;
}
} // namespace pal4::presentation
