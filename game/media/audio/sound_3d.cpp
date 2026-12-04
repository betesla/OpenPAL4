#include "media/audio/sound_3d.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
bool Finite(const std::array<float,3>& value) {
    return std::all_of(value.begin(),value.end(),[](float x){return std::isfinite(x);});
}
}
struct Sound3dServices::Impl {
    struct Voice { bool suspended{}; };
    std::uint64_t generation;
    SoundReader read;
    std::uint32_t next{1};
    std::map<std::uint32_t,Voice> voices;
    std::deque<Sound3dCommand> commands;
    Impl(std::uint64_t g,SoundReader r):generation(g),read(std::move(r)){}
    void Command(Sound3dCommandKind kind,std::uint32_t handle) {
        Sound3dCommand command;command.kind=kind;command.generation=generation;command.handle=handle;
        commands.push_back(std::move(command));
    }
};
Sound3dServices::Sound3dServices(std::uint64_t generation,SoundReader read)
    :impl_(std::make_unique<Impl>(generation,std::move(read))) {
    if(!generation || !impl_->read)throw std::invalid_argument("3D sound requires generation and asset reader");
}
Sound3dServices::~Sound3dServices()=default;
std::uint32_t Sound3dServices::Play(std::string_view path,const std::array<float,3>& position,
    std::uint32_t loops,float max_distance,float min_distance) {
    if(!HasOriginalSoundPrefix(path) || !HasWaveExtension(path) || !Finite(position) ||
       !std::isfinite(max_distance) || !std::isfinite(min_distance) || max_distance<0 || min_distance<0)
        throw std::invalid_argument("invalid 3D sound request");
    const auto member=path.substr(kOriginalSoundPrefix.size());
    if(member.size()<=4 || member.find_first_of("/\\:")!=std::string_view::npos || member.find("..")!=std::string_view::npos)
        throw std::invalid_argument("invalid 3D sound member");
    auto& p=*impl_;if(!p.next)throw std::overflow_error("3D sound handles exhausted");
    auto bytes=p.read(path);(void)InspectWave(bytes);
    Sound3dCommand command;command.kind=Sound3dCommandKind::play;command.generation=p.generation;
    command.handle=p.next;command.loops=loops;command.member=member;command.position=position;
    command.max_distance=max_distance;command.min_distance=min_distance;command.bytes=std::move(bytes);
    p.voices.emplace(p.next,Impl::Voice{});
    try {p.commands.push_back(std::move(command));} catch(...) {p.voices.erase(p.next);throw;}
    return p.next++;
}
bool Sound3dServices::Suspend(std::uint32_t handle){auto& p=*impl_;auto it=p.voices.find(handle);if(it==p.voices.end())return false;if(!it->second.suspended){p.Command(Sound3dCommandKind::suspend,handle);it->second.suspended=true;}return true;}
bool Sound3dServices::Resume(std::uint32_t handle){auto& p=*impl_;auto it=p.voices.find(handle);if(it==p.voices.end())return false;if(it->second.suspended){p.Command(Sound3dCommandKind::resume,handle);it->second.suspended=false;}return true;}
bool Sound3dServices::Stop(std::uint32_t handle){auto& p=*impl_;auto it=p.voices.find(handle);if(it==p.voices.end())return false;p.Command(Sound3dCommandKind::stop,handle);p.voices.erase(it);return true;}
bool Sound3dServices::SetPosition(std::uint32_t handle,const std::array<float,3>& position){auto& p=*impl_;if(!p.voices.contains(handle))return false;if(!Finite(position))throw std::invalid_argument("invalid 3D sound position");Sound3dCommand command;command.kind=Sound3dCommandKind::position;command.generation=p.generation;command.handle=handle;command.position=position;p.commands.push_back(std::move(command));return true;}
bool Sound3dServices::Exists(std::uint32_t handle)const noexcept{return impl_->voices.contains(handle);}
bool Sound3dServices::IsPlaying(std::uint32_t handle)const noexcept{const auto it=impl_->voices.find(handle);return it!=impl_->voices.end() && !it->second.suspended;}
std::optional<Sound3dCommand> Sound3dServices::TakeCommand(){auto& p=*impl_;if(p.commands.empty())return {};auto command=std::move(p.commands.front());p.commands.pop_front();return command;}
bool Sound3dServices::Event(std::uint64_t generation,std::uint32_t handle,std::string_view event){auto& p=*impl_;if(generation!=p.generation || !p.voices.contains(handle))return false;if(event=="completed" || event=="failed"){p.voices.erase(handle);return true;}if(event=="prepared" || event=="started" || event=="paused")return true;throw std::invalid_argument("unknown 3D sound event");}
}
