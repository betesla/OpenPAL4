#include "core/effects/world_uv_animation.h"
#include "core/scene/arena_source.h"
#include "core/compat/rw_dict_schema.h"
#include "core/scene/game_world_renderer.h"
#include "core/effects/uv_material_list.h"
#include <algorithm>
#include <cmath>
#include <bit>
#include <ostream>
#include <stdexcept>
namespace pal4::portable {
namespace {
void Require(bool b,const char* m){if(!b)throw std::logic_error(m);}
// Original six-schema order, shared with NativeWorldAsset's actual source view.
constexpr std::array<std::string_view,6> kinds{"","trans","clip","clipNA","water","sky"};
std::size_t Slot(std::string_view kind){const auto it=std::find(kinds.begin(),kinds.end(),kind);Require(it!=kinds.end(),"unknown world UV resource kind");return std::size_t(it-kinds.begin());}
}
struct WorldUvAnimations::Impl final:IGameWorldRenderRuntime {
    struct Layer final:IRwDictSchemaUpdateRuntime {
        std::shared_ptr<const std::vector<std::uint8_t>> bytes;
        std::shared_ptr<const UvMaterialBindings> bindings;
        std::vector<std::array<float,4>> colors;
        std::vector<std::uint32_t> list;
        std::unique_ptr<UvAnimationDictionary> dictionary;
        std::unique_ptr<UvAnimationPlayback> playback;
        void Load(const Scene& source,std::optional<std::vector<std::uint8_t>> original){
            bindings=source.uv_bindings;
            bool bound=false;for(const auto& draw:source.draws)for(const auto& name:draw.uv_animations)bound|=!name.empty();
            if(bindings)for(const auto& material:bindings->materials)for(const auto& name:material)bound|=!name.empty();
            bytes=source.uv_dictionary;
            if(!bytes&&original)bytes=std::make_shared<const std::vector<std::uint8_t>>(std::move(*original));
            Require(bool(bytes)||!bound,"bound original world UVA is missing");
            if(!bytes)return;
            Require(bindings&&bindings->draw_materials.size()==source.draws.size(),"original world UV material identities absent");
            for(std::size_t d=0;d<source.draws.size();++d){const auto id=bindings->draw_materials[d];Require(id<bindings->materials.size()&&bindings->materials[id]==source.draws[d].uv_animations,"world UV draw binding differs from source");
                colors.push_back({source.draws[d].color[0],source.draws[d].color[1],source.draws[d].color[2],source.draws[d].color[3]});}
            list=BuildUvMaterialList(*bindings);
            for(auto& id:list)++id;
            Rebuild({});
        }
        void Rebuild(const std::optional<UvAnimationPlaybackState>& state){
            if(!bytes)return;
            auto nextDictionary=std::make_unique<UvAnimationDictionary>(bytes);auto nextPlayback=nextDictionary->Bind(bindings->materials);
            if(state)nextPlayback->Restore(*state);
            playback=std::move(nextPlayback);dictionary=std::move(nextDictionary);
        }
        std::uint32_t ReadWord(std::uint32_t address)override{Require(address>=4&&address%4==0&&(address/4-1)<list.size(),"world UV list cursor outside source");return list[address/4-1];}
        std::uint32_t ListBegin(std::uint32_t token)override{Require(token==1,"foreign world UV list");return 4;}
        std::uint32_t ListEnd(std::uint32_t token)override{Require(token==1,"foreign world UV list");return static_cast<std::uint32_t>(4+4*list.size());}
        void AdvanceUVAnim(std::uint32_t id,float elapsed)override{Require(id&&bool(playback),"world UV material owner absent");playback->Advance(id-1,elapsed);}
        void ApplyUVAnim(std::uint32_t id)override{Require(id&&bool(playback),"world UV material owner absent");playback->Apply(id-1);}
        void Validate(float elapsed,float scale)const{if(playback)for(auto id:list)playback->ValidateAdvance(id-1,elapsed*scale);}
        void Advance(const RwDictSchema& schema,float elapsed){if(playback)(void)schema.Update(elapsed,*this);}
        void Retire(){playback.reset();dictionary.reset();}
    };
    // Authoritative world resource readiness and embedded schema operands. The
    // library objects/list storage are owned by the corresponding actual Layer.
    GameWorldObjectState state;
    static constexpr std::array<std::uint32_t,6> offsets{7,14,19,24,29,34};
    RwDictSchema Schema(std::size_t slot)const{
        const auto offset=offsets.at(slot);RwDictSchema schema;
        schema.dict=state.words[offset];schema.list=state.words[offset+1];
        schema.time_scale=std::bit_cast<float>(state.words[offset+2]);return schema;
    }
    void InitializeSchemas(){
        for(std::size_t slot=0;slot<layers.size();++slot){
            RwDictSchema schema;(void)schema.Initialize();
            if(layers[slot].playback){schema.dict=1;schema.list=1;}
            const auto offset=offsets[slot];state.words[offset]=schema.dict;
            state.words[offset+1]=schema.list;state.words[offset+2]=std::bit_cast<std::uint32_t>(schema.time_scale);
        }
        state.words[12]=1;
    }
    void UpdateUvAnimation(GameWorldObjectState& owner,std::uint32_t offset,std::uint32_t bits)override{
        Require(&owner==&state,"foreign world UV schema storage");
        const auto found=std::find(offsets.begin(),offsets.end(),offset);
        Require(found!=offsets.end(),"unknown world UV schema offset");
        const auto slot=std::size_t(found-offsets.begin());layers[slot].Advance(Schema(slot),std::bit_cast<float>(bits));
    }
    void RenderWorld(std::uint32_t)override{throw std::logic_error("UV update owner cannot render a world");}
    std::array<Layer,6> layers;
    WorldUvAnimationState saved;
    bool suspended{},busy{},failed{};
    void Idle()const{Require(!busy&&!failed,"world UV update is active or failed");}
};
WorldUvAnimations::WorldUvAnimations(const ArenaResources& arena,ArenaSource& source):impl_(std::make_unique<Impl>()){
    Require(!arena.world.draws.empty(),"world UV owner requires a loaded original world");
    const auto directory="gamedata\\PALWorld\\"+arena.description.world+"\\"+arena.description.scene+"\\";
    impl_->layers[0].Load(arena.world,arena.world.uv_dictionary?std::nullopt:source.ReadObjectMember(directory,arena.description.scene+".uva"));
    std::array<bool,6> seen{true,false,false,false,false,false};
    for(const auto& layer:arena.environment){const auto index=Slot(layer.kind);Require(!seen[index],"duplicate world UV resource role");seen[index]=true;
        impl_->layers[index].Load(layer.mesh,layer.mesh.uv_dictionary?std::nullopt:source.ReadObjectMember(directory,arena.description.scene+"_"+layer.kind+".uva"));}
    impl_->InitializeSchemas();
}
WorldUvAnimations::~WorldUvAnimations()=default;
WorldUvAnimations::WorldUvAnimations(const Scene& world,std::span<const WorldUvLayer> environment,const WorldUvDataReader& reader):impl_(std::make_unique<Impl>()){
    Require(!world.draws.empty()&&bool(reader),"world UV owner requires original world and resource reader");
    auto load=[&](std::string_view kind,const Scene& mesh){
        impl_->layers[Slot(kind)].Load(mesh,mesh.uv_dictionary?std::nullopt:reader(kind));
    };
    load("",world);std::array<bool,6> seen{true,false,false,false,false,false};
    for(const auto& layer:environment){
        const auto index=Slot(layer.kind);Require(!seen[index]&&layer.mesh,"duplicate or absent world UV resource role");seen[index]=true;load(layer.kind,*layer.mesh);
    }
    impl_->InitializeSchemas();
}
void WorldUvAnimations::Advance(float elapsed){
    auto& s=*impl_;s.Idle();Require(!s.suspended&&std::isfinite(elapsed)&&elapsed>=0,"invalid or suspended world UV update");
    for(std::size_t slot=0;slot<s.layers.size();++slot)s.layers[slot].Validate(elapsed,s.Schema(slot).time_scale);
    s.busy=true;try{Require(GameWorldRenderer::UpdateRenderParameters(s.state,std::bit_cast<std::uint32_t>(elapsed),s),"world UV resources are not ready");s.busy=false;}catch(...){s.busy=false;s.failed=true;throw;}
}
std::vector<DrawAppearance> WorldUvAnimations::Appearance(std::string_view kind)const{
    const auto& s=*impl_;s.Idle();Require(!s.suspended,"world UV drawing while resources are suspended");const auto& layer=s.layers[Slot(kind)];
    if(!layer.playback)return {};
    std::vector<DrawAppearance> result;result.reserve(layer.colors.size());
    for(std::size_t d=0;d<layer.colors.size();++d){DrawAppearance draw;draw.visible=true;draw.color=layer.colors[d];draw.uv=layer.playback->Matrices(layer.bindings->draw_materials[d]);result.push_back(std::move(draw));}
    return result;
}
WorldUvAppearanceProvider WorldUvAnimations::Provider(){
    const auto weak=weak_from_this();Require(!weak.expired(),"world UV provider requires its shared resource owner");
    return [weak](std::string_view kind){auto owner=weak.lock();Require(bool(owner),"world UV resource owner retired");return owner->Appearance(kind);};
}
WorldUvAnimationState WorldUvAnimations::Capture()const{
    const auto& s=*impl_;s.Idle();if(s.suspended)return s.saved;
    WorldUvAnimationState result;for(std::size_t i=0;i<s.layers.size();++i)if(s.layers[i].playback)result[i]=s.layers[i].playback->Capture();return result;
}
void WorldUvAnimations::Suspend(){
    auto& s=*impl_;s.Idle();if(s.suspended)return;s.saved=Capture();for(auto& layer:s.layers)layer.Retire();s.state.words[12]=0;s.suspended=true;
}
void WorldUvAnimations::Resume(){
    auto& s=*impl_;s.Idle();if(!s.suspended)return;
    try{for(std::size_t i=0;i<s.layers.size();++i)s.layers[i].Rebuild(s.saved[i]);s.state.words[12]=1;s.suspended=false;}
    catch(...){for(auto& layer:s.layers)layer.Retire();throw;}
}
bool WorldUvAnimations::Suspended()const{return impl_->suspended;}
bool WorldUvAnimations::ReadyForRender()const{
    const auto& s=*impl_;s.Idle();
    Require((s.state.words[12]!=0)==!s.suspended,"world readiness disagrees with resource lifecycle");
    return s.state.words[12]!=0;
}
void WorldUvAnimations::WriteReport(std::ostream& out)const{
    const auto state=Capture();out<<"{\"suspended\":"<<(Suspended()?"true":"false")<<",\"layers\":[";
    for(std::size_t layer=0;layer<state.size();++layer){
        if(layer)out<<',';if(!state[layer]){out<<"null";continue;}
        const auto& value=*state[layer];out<<"{\"material_count\":"<<value.materials.size()<<",\"bound\":[";bool first=true;
        for(std::size_t id=0;id<value.materials.size();++id){const auto& material=value.materials[id];
            if(std::none_of(material.slots.begin(),material.slots.end(),[](const auto& name){return !name.empty();}))continue;
            if(!first)out<<',';first=false;out<<"{\"material\":"<<id<<",\"time_bits\":[";
            for(unsigned slot=0;slot<8;++slot){if(slot)out<<',';out<<std::bit_cast<std::uint32_t>(material.times[slot]);}
            out<<"],\"uv_bits\":[";
            for(unsigned channel=0;channel<2;++channel)for(unsigned component=0;component<6;++component){if(channel||component)out<<',';out<<std::bit_cast<std::uint32_t>(material.matrices[channel][component]);}
            out<<"]}";
        }out<<"]}";
    }out<<"]}";
}

}
