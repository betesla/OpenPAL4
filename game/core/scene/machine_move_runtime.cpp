#include "core/scene/machine_move_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include <utility>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace pal4::portable {
struct MachineMoveServices::Impl {
    ObjectMemory& memory;TaskStateViews& views;pal4::GomTaskBase base;std::uint32_t owner;SetPosition position;MachineMoveSpawnCallbacks spawn;MachineMoveEffectServices effects;MachineMoveAudioServices audio;std::function<std::uint32_t(std::uint32_t)> clump_frame;pal4::MoveTaskEffectHandle temporary{};bool helper_pending{};
    Impl(ObjectMemory& m,TaskStateViews& v,pal4::ScriptObjectTaskRuntime& t,std::uint32_t o,SetPosition p):memory(m),views(v),base(t),owner(o),position(std::move(p)){if(!owner||!position)throw std::invalid_argument("Machine Move0 position service missing");}
    SetPosition rotation;
    std::function<std::array<float,3>()> frame_forward;
    std::function<std::array<float,3>(std::array<float,3>)> compose_frame_rotation;
    std::function<void(pal4::MoveTaskEffectHandle)> effect_parent;
};
MachineMoveServices::MachineMoveServices(ObjectMemory& m,TaskStateViews& v,pal4::ScriptObjectTaskRuntime& t,std::uint32_t o,SetPosition p):impl_(std::make_unique<Impl>(m,v,t,o,std::move(p))){}
MachineMoveServices::~MachineMoveServices()=default;
void MachineMoveServices::BindSelfRotation(std::function<std::array<float,3>()> forward,std::function<std::array<float,3>(std::array<float,3>)> rotate,std::function<void(pal4::MoveTaskEffectHandle)> parent){impl_->frame_forward=std::move(forward);impl_->compose_frame_rotation=std::move(rotate);impl_->effect_parent=std::move(parent);}
pal4::MoveTaskVector MachineMoveServices::FrameForwardVector(std::uint32_t owner){if(owner!=impl_->owner || !impl_->frame_forward)throw std::logic_error("Machine frame forward is not bound");const auto v=impl_->frame_forward();return {v[0],v[1],v[2]};}
pal4::MoveTaskVector MachineMoveServices::UpdateFrameRotation(std::uint32_t owner,const pal4::MoveTaskVector& delta){if(owner!=impl_->owner || !impl_->compose_frame_rotation)throw std::logic_error("Machine frame rotation is not bound");const auto v=impl_->compose_frame_rotation({delta.x,delta.y,delta.z});return {v[0],v[1],v[2]};}
void MachineMoveServices::RotateOwner(std::uint32_t owner,const pal4::MoveTaskVector& value,std::uint32_t mode){SetOwnerRotation(owner,value,mode);}
void MachineMoveServices::SetEffectProperties(std::uint32_t handle,std::uint32_t){if(!impl_->effect_parent)throw std::logic_error("Machine effect parent is not bound");impl_->effect_parent({ReadWord(handle),ReadWord(handle+4)});}
void MachineMoveServices::BindEffects(MachineMoveEffectServices e){if(impl_->effects.create||!e.create||!e.contains||!e.stop||!e.visibility)throw std::invalid_argument("Machine Move0 effect services incomplete or already bound");impl_->effects=std::move(e);}
void MachineMoveServices::BindAudio(MachineMoveAudioServices a){if(impl_->audio.play||!a.play||!a.exists||!a.playing||!a.stop||!a.pause)throw std::invalid_argument("Machine Move0 audio services incomplete or already bound");impl_->audio=std::move(a);}
bool MachineMoveServices::AudioBound()const noexcept{return bool(impl_->audio.play);}
void MachineMoveServices::BindRotation(SetPosition rotation){
    if(!rotation||impl_->rotation)throw std::invalid_argument("Machine rotation service invalid or already bound");
    impl_->rotation=std::move(rotation);
}
void MachineMoveServices::BindClumpFrame(std::function<std::uint32_t(std::uint32_t)> f){if(!f||impl_->clump_frame)throw std::invalid_argument("Machine clump frame resolver invalid");impl_->clump_frame=std::move(f);}
void MachineMoveServices::BindSpawn(MachineMoveSpawnCallbacks c){if(impl_->spawn.allocate||!c.allocate||!c.allocate_helper||!c.free||!c.add_reverse||!c.insert_owner||!c.notify_previous||!c.construct_helper||!c.add_helper||!c.set_helper_owner||!c.mark_processed)throw std::invalid_argument("Machine Move0 spawn services incomplete or already bound");impl_->spawn=std::move(c);}
std::uint32_t MachineMoveServices::AllocateMemory(std::uint32_t n){if(!impl_->spawn.allocate)throw std::logic_error("Machine Move0 spawn services not bound");if(impl_->helper_pending && n==0x40u){impl_->helper_pending=false;return impl_->spawn.allocate_helper(n);}return impl_->spawn.allocate(n);}
void MachineMoveServices::AddReverseTask(std::uint32_t a,std::uint32_t b,std::uint32_t c){if(!impl_->spawn.add_reverse)throw std::logic_error("Machine Move0 spawn services not bound");impl_->spawn.add_reverse(a,b,c);}
void MachineMoveServices::InsertOwnerTask(std::uint32_t a,std::uint32_t b){if(!impl_->spawn.insert_owner)throw std::logic_error("Machine Move0 spawn services not bound");impl_->spawn.insert_owner(a,b);impl_->helper_pending=true;}
void MachineMoveServices::NotifyPreviousTask(std::uint32_t a){if(!impl_->spawn.notify_previous)throw std::logic_error("Machine Move0 spawn services not bound");impl_->helper_pending=false;impl_->spawn.notify_previous(a);}
std::uint32_t MachineMoveServices::ConstructHelperTask(std::uint32_t a){if(!impl_->spawn.construct_helper)throw std::logic_error("Machine Move0 spawn services not bound");return impl_->spawn.construct_helper(a);}
void MachineMoveServices::AddHelperTask(std::uint32_t a,std::uint32_t b,std::uint32_t c,std::uint32_t d,std::uint32_t e){if(!impl_->spawn.add_helper)throw std::logic_error("Machine Move0 spawn services not bound");impl_->spawn.add_helper(a,b,c,d,e);}
void MachineMoveServices::SetHelperOwner(std::uint32_t a,std::uint32_t b){if(!impl_->spawn.set_helper_owner)throw std::logic_error("Machine Move0 spawn services not bound");impl_->spawn.set_helper_owner(a,b);}
void MachineMoveServices::MarkProcessed(std::uint32_t a){if(!impl_->spawn.mark_processed)throw std::logic_error("Machine Move0 spawn services not bound");impl_->spawn.mark_processed(a);}
void MachineMoveServices::BaseConstruct(std::uint32_t p){(void)impl_->base.Construct(impl_->views.TaskStateAt(p));}
void MachineMoveServices::BaseDestruct(std::uint32_t p){(void)impl_->base.Destroy(impl_->views.TaskStateAt(p));}
std::uint8_t MachineMoveServices::TransientInitialByte(){return 0;}
std::uint8_t MachineMoveServices::ReadByte(std::uint32_t p){return impl_->memory.ReadByte(p);}
std::uint32_t MachineMoveServices::ReadWord(std::uint32_t p){if(impl_->clump_frame){const auto clump=impl_->memory.ReadDword(impl_->owner+0x14);if(clump && p==clump+4u)return impl_->clump_frame(clump);}return impl_->memory.ReadDword(p);}
void MachineMoveServices::WriteByte(std::uint32_t p,std::uint8_t v){impl_->memory.WriteByte(p,v);}
void MachineMoveServices::WriteWord(std::uint32_t p,std::uint32_t v){impl_->memory.WriteDword(p,v);}
void MachineMoveServices::FreeMemory(std::uint32_t p){if(impl_->spawn.free)impl_->spawn.free(p);else if(p)(void)impl_->memory.Free(p);}
void MachineMoveServices::ConstructNameNode(std::uint32_t p){WriteWord(p,0);WriteWord(p+4,0);}
void MachineMoveServices::ReleaseText(std::uint32_t p){(void)SetErrorFlag(p,1);}
bool MachineMoveServices::AudioIsActive(std::uint32_t p){const auto h=ReadWord(p);if(!h)return false;if(!impl_->audio.exists)throw std::logic_error("Machine Move0 sound owner is not bound");return impl_->audio.exists(h);}
void MachineMoveServices::AudioPlaySound(std::uint32_t p){const auto h=ReadWord(p);if(h){if(!impl_->audio.stop)throw std::logic_error("Machine Move0 sound owner is not bound");impl_->audio.stop(h);WriteWord(p,0);}}
bool MachineMoveServices::EffectNeedsUpdate(std::uint32_t p){pal4::MoveTaskEffectHandle h{ReadWord(p),ReadWord(p+4)};if(!h.second)return false;if(!impl_->effects.contains)throw std::logic_error("Machine Move0 effect owner is not bound");return impl_->effects.contains(h);}
void MachineMoveServices::EffectUpdate(std::uint32_t p){if(!impl_->effects.stop)throw std::logic_error("Machine Move0 effect owner is not bound");pal4::MoveTaskEffectHandle h{ReadWord(p),ReadWord(p+4)};impl_->effects.stop(h);WriteWord(p,h.first);WriteWord(p+4,h.second);}
void MachineMoveServices::EffectReset(std::uint32_t p){WriteWord(p,0xffffffffu);WriteWord(p+4,0);}
std::uint32_t MachineMoveServices::BuildSoundPath(std::uint32_t record,std::string_view suffix){const auto source=ReadWord(record+4);const auto n=CStringLength(source);if(n>4096-suffix.size())throw std::length_error("Machine sound path too long");const auto path=impl_->memory.Allocate(static_cast<std::uint32_t>(n+suffix.size()+1));for(unsigned i=0;i<n;++i)WriteByte(path+i,ReadByte(source+i));for(unsigned i=0;i<suffix.size();++i)WriteByte(path+n+i,static_cast<std::uint8_t>(suffix[i]));WriteByte(path+n+static_cast<std::uint32_t>(suffix.size()),0);return path;}
void MachineMoveServices::ReleaseSoundPath(std::uint32_t p){if(p)(void)impl_->memory.Free(p);}
std::uint32_t MachineMoveServices::EmptyStringAddress(){return 0;}
std::uint32_t MachineMoveServices::PlayMusic(std::uint32_t p,std::uint32_t repeats){if(!impl_->audio.play)throw std::logic_error("Machine Move0 sound owner is not bound");std::string name;for(unsigned i=0;i<CStringLength(p);++i)name.push_back(char(ReadByte(p+i)));return impl_->audio.play(name,std::bit_cast<std::int32_t>(repeats));}
pal4::MoveTaskEffectHandle MachineMoveServices::CreateEffect(std::uint32_t name,std::uint32_t position,std::uint32_t repeats,bool clip){
    if(!impl_->effects.create||impl_->temporary.second)throw std::logic_error("Machine Move0 effect owner is not bound or temporary live");
    std::string text;for(unsigned i=0;i<4096;++i){const auto c=ReadByte(name+i);if(!c)break;if(i==4095)throw std::length_error("Machine effect name too long");text.push_back(char(c));}
    std::array<float,3> p{};
    if(position==pal4::MoveSelfRotateTask::kEffectPosition)
        p={0.f,1.f,1.f}; // Original 84B1DC anchor before the effect is parented.
    else for(unsigned i=0;i<p.size();++i)p[i]=std::bit_cast<float>(ReadWord(position+i*4));
    impl_->temporary=impl_->effects.create(text,p,std::bit_cast<std::int32_t>(repeats),clip);
    return impl_->temporary;
}
void MachineMoveServices::ReleaseTemporaryEffect(pal4::MoveTaskEffectHandle h){if(h.first!=impl_->temporary.first||h.second!=impl_->temporary.second)throw std::logic_error("foreign Machine temporary effect");impl_->temporary={};}
void MachineMoveServices::SetEffectVisibility(std::uint32_t p,std::uint32_t visibility){if(!impl_->effects.visibility)throw std::logic_error("Machine Move0 effect owner is not bound");impl_->effects.visibility({ReadWord(p),ReadWord(p+4)},visibility);}
float MachineMoveServices::InterpolateFloat(float a,float b,float f,std::uint32_t mode){if(mode)throw std::logic_error("unsupported Machine interpolation mode");const float inverse=1.f-f;const float left=inverse*a;const float right=b*f;return left+right;}
void MachineMoveServices::SetOwnerPosition(std::uint32_t p,const pal4::MoveTaskVector& v,std::uint32_t mode){if(p!=impl_->owner||mode||!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::invalid_argument("invalid Machine Move0 position");impl_->position(p,v);for(unsigned i=0;i<3;++i)WriteWord(p+0xacu+i*4u,std::bit_cast<std::uint32_t>(i==0?v.x:i==1?v.y:v.z));}
void MachineMoveServices::SetOwnerRotation(std::uint32_t p,const pal4::MoveTaskVector& v,std::uint32_t mode){
    if(p!=impl_->owner||mode||!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))
        throw std::invalid_argument("invalid Machine rotation");
    if(!impl_->rotation)throw std::logic_error("Machine rotation service not bound");
    impl_->rotation(p,v);
    const std::array angles{v.x,v.y,v.z};
    for(unsigned i=0;i<angles.size();++i)WriteWord(p+0xa0u+i*4u,std::bit_cast<std::uint32_t>(angles[i]));
}
std::uint32_t MachineMoveServices::CStringLength(std::uint32_t p){if(!p)return 0;for(std::uint32_t i=0;i<4096;++i)if(!ReadByte(p+i))return i;throw std::length_error("Machine Move0 text length");}
void MachineMoveServices::ThrowLength(){throw std::length_error("Machine Move0 text length");}
std::uint32_t MachineMoveServices::SetErrorFlag(std::uint32_t p,std::uint8_t){const auto data=ReadWord(p+4);if(data){const auto refs=ReadByte(data-1);if(refs==0||refs==255)FreeMemory(data-1);else WriteByte(data-1,refs-1);}WriteWord(p+4,0);WriteWord(p+8,0);WriteWord(p+12,0);return 0;}
void MachineMoveServices::ReallocateText(std::uint32_t p,std::uint32_t n){if(!n||n>4096)throw std::invalid_argument("Machine Move0 text allocation");const auto old=ReadWord(p+4);if(old){const auto refs=ReadByte(old-1);if(refs==0||refs==255)FreeMemory(old-1);else WriteByte(old-1,refs-1);}const auto storage=impl_->memory.Allocate(n+2);WriteByte(storage,0);WriteWord(p+4,storage+1);WriteWord(p+8,0);WriteWord(p+12,n);}
void MachineMoveServices::CopyBytes(std::uint32_t dst,std::uint32_t src,std::uint32_t n){for(std::uint32_t i=0;i<n;++i)WriteByte(dst+i,ReadByte(src+i));}
std::uint8_t MachineMoveServices::AudioIsPlaying(std::uint32_t p){const auto h=ReadWord(p);if(!h)return 0;if(!impl_->audio.playing)throw std::logic_error("Machine Move0 sound owner is not bound");return impl_->audio.playing(h);}
std::uint8_t MachineMoveServices::AudioStopSound(std::uint32_t p){AudioPlaySound(p);return 1;}
std::uint8_t MachineMoveServices::AudioPauseSound(std::uint32_t p){const auto h=ReadWord(p);if(!h)return 0;if(!impl_->audio.pause)throw std::logic_error("Machine Move0 sound owner is not bound");impl_->audio.pause(h);return 1;}
MachineMoveRuntime::MachineMoveRuntime(pal4::IMoveTaskRuntime& runtime,std::uint32_t task,std::uint32_t owner):runtime_(runtime),task_(task),owner_(owner){
    if(!task || task>std::numeric_limits<std::uint32_t>::max()-0x98u || !owner || runtime.ReadWord(task)!=pal4::MoveTask::kVtable || runtime.ReadWord(task+0x94u)!=owner)throw std::invalid_argument("invalid Machine Move0 task owner");
    const float duration=std::bit_cast<float>(runtime.ReadWord(task+0x44u));
    if(!std::isfinite(duration)||duration<=0)throw std::invalid_argument("invalid Machine Move0 duration");
    for(unsigned i=0;i<3;++i)if(!std::isfinite(std::bit_cast<float>(runtime.ReadWord(task+0x54u+i*4u))))throw std::invalid_argument("invalid Machine Move0 target");
}
void MachineMoveRuntime::Begin(){
    if(begun_||failed_)throw std::logic_error("Machine Move0 already started or failed");
    if(runtime_.ReadWord(task_+0x94u)!=owner_)throw std::logic_error("Machine Move0 owner changed");
    // The injected shared runtime must explicitly opt into resource handling.
    // Until the Machine resource owner is integrated, reject authored assets.
    if(runtime_.ReadWord(task_+0x68u)){auto* services=dynamic_cast<MachineMoveServices*>(&runtime_);if(!services||!services->AudioBound())throw std::logic_error("Machine Move0 sound owner is not bound");}
    begun_=true;try{if(!pal4::MoveTask::Enter(task_,runtime_))throw std::logic_error("Machine Move0 enter failed");}catch(...){failed_=true;throw;}
}
void MachineMoveRuntime::Tick(float seconds){
    if(!begun_||failed_)throw std::logic_error("Machine Move0 not running");
    if(!std::isfinite(seconds)||seconds<0)throw std::invalid_argument("invalid Machine Move0 delta");
    if(runtime_.ReadWord(task_+0x94u)!=owner_)throw std::logic_error("Machine Move0 owner changed");
    try{(void)pal4::MoveTask::Update(task_,seconds,runtime_);}catch(...){failed_=true;throw;}
}
bool MachineMoveRuntime::Complete()const{if(!begun_||failed_)throw std::logic_error("Machine Move0 completion unavailable");return runtime_.ReadByte(task_+0x3cu)!=0;}
}
