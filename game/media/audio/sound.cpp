#include "media/audio/sound.h"
#include "core/scripting/script_sound_2d.h"
#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <ostream>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool valid,const char* message){if(!valid)throw std::runtime_error(message);}
enum class Phase {queued,prepared,playing,paused,completed,stopped,failed};
const char* Name(Phase phase) {
    switch(phase){case Phase::queued:return "queued";case Phase::prepared:return "prepared";case Phase::playing:return "playing";case Phase::paused:return "paused";case Phase::completed:return "completed";case Phase::stopped:return "stopped";case Phase::failed:return "failed";}
    return "unknown";
}
bool Terminal(Phase phase){return phase==Phase::completed || phase==Phase::stopped || phase==Phase::failed;}
}
struct SoundServices::Impl final:pal4::IScriptSound2dRuntime {
    struct Sample {std::uint32_t handle{};std::string member;std::int32_t loops{};std::size_t bytes{};WaveInfo wave;Phase phase{Phase::queued};unsigned starts{},pauses{};std::string error;bool dialogue{};};
    float dialogue_gain{1.f};
    static constexpr std::uint32_t executor=0x1000,source=0x2000,audio=1;
    IScriptContextServices& next;const std::uint64_t generation;SoundReader read;
    std::string requested_name;std::uint32_t next_handle{1},next_script_id{},current{},calls{},rejected_dialogue_voice_names{};
    std::map<std::uint32_t,Sample> samples;
    std::map<std::int32_t,std::uint32_t> ids;
    std::deque<SoundCommand> commands;
    Impl(IScriptContextServices& n,std::uint64_t g,SoundReader r):next(n),generation(g),read(std::move(r)){}
    std::string_view SoundName(std::uint32_t token) override{Require(token==source,"invalid sound name handle");return requested_name;}
    std::uint32_t AudioManager() override{return audio;}
    std::uint32_t ScriptExecutor() override{return executor;}
    std::uint32_t PlaySound(std::uint32_t manager,std::uint32_t name,std::string_view path,std::int32_t mode) override {
        Require(manager==audio && name==source && mode>=0,"invalid 2D sound binding");
        Require(next_handle<std::numeric_limits<std::uint32_t>::max(),"sound handle limit");
        auto bytes=read(path);const auto wave=InspectWave(bytes);const auto handle=next_handle++;
        Sample sample;sample.handle=handle;sample.member=requested_name+".wav";sample.loops=mode;sample.bytes=bytes.size();sample.wave=wave;
        samples.emplace(handle,sample);commands.push_back({SoundCommandKind::play,generation,handle,sample.member,mode,std::move(bytes)});return handle;
    }
    std::int32_t InsertSoundId(std::uint32_t owner,std::uint32_t handle) override {
        Require(owner==executor && samples.contains(handle) && next_script_id<=std::uint32_t(std::numeric_limits<std::int32_t>::max()),"invalid script sound ID");
        const auto id=static_cast<std::int32_t>(next_script_id++);ids.emplace(id,handle);return id;
    }
    void SetCurrentHandle(std::uint32_t address,std::uint32_t handle) override{Require(address==executor+0x20 && samples.contains(handle),"invalid current sound handle");current=handle;}
    std::uint32_t CheckActive(std::uint32_t address) override{Require(address==executor+0x20,"invalid sound status address");return current && samples.contains(current) && !Terminal(samples.at(current).phase);}
    void Stop(std::uint32_t handle) {
        const auto found=samples.find(handle);if(found==samples.end() || Terminal(found->second.phase))return;
        found->second.phase=Phase::stopped;commands.push_back({SoundCommandKind::stop,generation,handle,found->second.member,0,{}});if(current==handle)current=0;
    }
    std::uint32_t StopCurrent(std::uint32_t address) override{Require(address==executor+0x20,"invalid sound stop address");const auto handle=current;Stop(handle);return handle?1:0;}
    std::uint32_t RemoveSoundId(std::uint32_t owner,std::int32_t id) override {Require(owner==executor,"invalid script sound owner");const auto found=ids.find(id);if(found==ids.end())return 0;Stop(found->second);ids.erase(found);return 1;}
};
SoundServices::SoundServices(IScriptContextServices& next,std::uint64_t generation,SoundReader read):impl_(std::make_unique<Impl>(next,generation,std::move(read))){}
SoundServices::~SoundServices()=default;
void SoundServices::OnCall(const ScriptRequest& request){impl_->next.OnCall(request);}
ScriptResponse SoundServices::Invoke(const ScriptRequest& request) {
    const auto& call=request.call;
    if(call.system_id==133) {
        Require(call.arguments.size()==2,"invalid 2D sound arguments");const auto& name=std::get<std::string>(call.arguments[0]);
        Require(!name.empty() && name.size()<=128 && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos,"invalid 2D sound resource name");
        impl_->requested_name=name;++impl_->calls;
        const auto mode=std::get<std::int32_t>(call.arguments[1]);
        try{return {pal4::ScriptSound2d::Play(Impl::source,mode,*impl_),false};}
        catch(const OriginalSoundNotFound&){
            // The original overnight script requests this optional cue even
            // in installations that do not contain the sample.
            if(mode<0 && (mode!=-1 || name!="WJ024"))throw;
            // A missing sample yields a zero current handle for both one-shot
            // and looping WavePlay calls. The script continues without waiting.
            impl_->current=0;return {std::int32_t(-1),false};
        }
    }
    if(call.system_id==134){Require(call.arguments.empty(),"invalid sound stop arguments");++impl_->calls;(void)pal4::ScriptSound2d::StopCurrent(*impl_);return {};}
    if(call.system_id==135){Require(call.arguments.size()==1,"invalid sound ID arguments");++impl_->calls;(void)pal4::ScriptSound2d::StopId(std::get<std::int32_t>(call.arguments[0]),*impl_);return {};}
    return impl_->next.Invoke(request);
}
std::uint32_t SoundServices::PlayUiSound(std::string_view name,std::uint32_t repeats){
    Require(!name.empty() && name.size()<=128 && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string_view::npos && repeats>0 && repeats<=std::uint32_t(std::numeric_limits<std::int32_t>::max()),"invalid UI sound request");
    impl_->requested_name=name;
    return impl_->PlaySound(Impl::audio,Impl::source,"gamedata\\PALSound\\"+std::string(name)+".wav",static_cast<std::int32_t>(repeats));
}
std::uint32_t SoundServices::PlayNamedSound(std::string_view name,std::int32_t repeats){
    Require(name.ends_with(".wav") && name.size()>4 && name.size()<=132 && repeats>=0,"invalid named sound");
    const auto stem=name.substr(0,name.size()-4);Require(stem.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string_view::npos,"invalid named sound member");
    impl_->requested_name=stem;return impl_->PlaySound(Impl::audio,Impl::source,"gamedata\\PALSound\\"+std::string(name),repeats);
}
std::optional<SoundCommand> SoundServices::TakeCommand(){if(impl_->commands.empty())return {};auto command=std::move(impl_->commands.front());impl_->commands.pop_front();return command;}
std::uint32_t SoundServices::PlayDialogueVoice(std::string_view path){
    constexpr std::string_view prefix="gamedata\\PALSound\\";
    Require(path.starts_with(prefix) && path.ends_with(".mp3"),"invalid dialogue voice path");
    const auto member=path.substr(prefix.size());const auto id=member.substr(0,member.size()-4);
    // The original dialogue issues one sample request with the supplied name.
    // Unplayable names return an empty handle, allowing the text wait to proceed.
    if(id.empty() || id.size()>128 ||
       id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string_view::npos){
        ++impl_->rejected_dialogue_voice_names;
        return 0;
    }
    auto bytes=impl_->read(path);if(bytes.empty())return 0;
    Require(impl_->next_handle<std::numeric_limits<std::uint32_t>::max(),"sound handle limit");
    const auto handle=impl_->next_handle++;
    Impl::Sample sample{};sample.handle=handle;sample.member=member;sample.loops=1;sample.bytes=bytes.size();sample.dialogue=true;
    impl_->samples.emplace(handle,sample);
    impl_->commands.push_back({SoundCommandKind::play,impl_->generation,handle,sample.member,1,std::move(bytes)});
    return handle;
}
void SoundServices::SetDialogueGain(float gain){
    Require(std::isfinite(gain) && gain>=0.f && gain<=3.f,"invalid dialogue gain");
    impl_->dialogue_gain=gain;
}
float SoundServices::DialogueGain() const noexcept{return impl_->dialogue_gain;}
bool SoundServices::IsDialogueSample(std::uint32_t handle) const noexcept{
    const auto i=impl_->samples.find(handle);
    return i!=impl_->samples.end() && i->second.dialogue;
}
void SoundServices::StopSample(std::uint32_t handle){impl_->Stop(handle);}
void SoundServices::PauseSample(std::uint32_t h){const auto it=impl_->samples.find(h);if(it==impl_->samples.end()||Terminal(it->second.phase))return;impl_->commands.push_back({SoundCommandKind::pause,impl_->generation,h,it->second.member,0,{}});}
void SoundServices::ResumeSample(std::uint32_t h){const auto it=impl_->samples.find(h);if(it==impl_->samples.end()||Terminal(it->second.phase))return;impl_->commands.push_back({SoundCommandKind::resume,impl_->generation,h,it->second.member,0,{}});}
std::uint32_t SoundServices::PlayEffectSample(std::string_view path,bool once){
    if(!HasOriginalSoundPrefix(path) || !HasWaveExtension(path))
        throw std::runtime_error("invalid effect sample path: " + std::string(path));
    const auto name=path.substr(kOriginalSoundPrefix.size(),path.size()-kOriginalSoundPrefix.size()-4);
    Require(!name.empty()&&name.size()<=128&&name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==std::string_view::npos,"invalid effect sample name");
    impl_->requested_name=name;
    return impl_->PlaySound(Impl::audio,Impl::source,path,once?1:0);
}
bool SoundServices::SampleExists(std::uint32_t h)const{const auto it=impl_->samples.find(h);return it!=impl_->samples.end()&&!Terminal(it->second.phase);}
bool SoundServices::SamplePlaying(std::uint32_t h)const{const auto it=impl_->samples.find(h);return it!=impl_->samples.end()&&(it->second.phase==Phase::queued||it->second.phase==Phase::prepared||it->second.phase==Phase::playing);}
bool SoundServices::Event(std::uint64_t generation,std::uint32_t handle,std::string_view event,std::string_view error) {
    if(generation!=impl_->generation)return false;
    const auto found=impl_->samples.find(handle);if(found==impl_->samples.end())return false;auto& sample=found->second;
    if(Terminal(sample.phase))return false;
    if(event=="prepared"){if(sample.phase!=Phase::queued)return false;sample.phase=Phase::prepared;}
    else if(event=="started"){if(sample.phase!=Phase::prepared && sample.phase!=Phase::paused)return false;sample.phase=Phase::playing;++sample.starts;}
    else if(event=="paused"){if(sample.phase!=Phase::playing)return false;sample.phase=Phase::paused;++sample.pauses;}
    else if(event=="completed"){if(sample.phase!=Phase::playing && sample.phase!=Phase::paused)return false;sample.phase=Phase::completed;if(impl_->current==handle)impl_->current=0;}
    else if(event=="failed"){sample.phase=Phase::failed;sample.error=error;if(impl_->current==handle)impl_->current=0;}
    else throw std::invalid_argument("unknown sound platform event");
    return true;
}
void SoundServices::WriteReport(std::ostream& out) const {
    out<<"{\"generation\":"<<impl_->generation<<",\"calls\":"<<impl_->calls<<",\"current_handle\":"<<impl_->current<<",\"script_ids\":"<<impl_->ids.size()<<",\"rejected_dialogue_voice_names\":"<<impl_->rejected_dialogue_voice_names<<",\"samples\":[";bool first=true;
    for(const auto& [handle,s]:impl_->samples){if(!first)out<<',';first=false;
        out<<"{\"handle\":"<<handle<<",\"member\":\""<<s.member<<"\",\"loops\":"<<s.loops<<",\"bytes\":"<<s.bytes<<",\"codec\":"<<s.wave.codec<<",\"channels\":"<<s.wave.channels
            <<",\"sample_rate\":"<<s.wave.sample_rate<<",\"bits\":"<<s.wave.bits<<",\"data_bytes\":"<<s.wave.data_bytes<<",\"phase\":\""<<Name(s.phase)<<"\",\"starts\":"<<s.starts<<",\"pauses\":"<<s.pauses<<'}';
    }
    out<<"]}";
}
}
