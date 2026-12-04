#include "core/effects/shadow_atomic_flags.h"
#include "core/scene/camera_visibility_callbacks.h"
#include <cctype>
#include <stdexcept>
namespace pal4::portable {
namespace {
class Flags final:public ICameraAtomicUserDataRuntime {
    ActorRenderBindings& bindings_;ShadowHookNames& names_;
    std::vector<std::pair<std::size_t,std::size_t>> arrays_;
    std::vector<std::vector<std::uint32_t>> items_;
    std::string_view text_;std::string query_;bool temporary_{};
    static constexpr std::uint32_t atomicBase=0x10000,geometryBase=0x100000,arrayBase=0x2000000;
    std::size_t Geometry(std::uint32_t token)const{
        if(token<geometryBase || (token-geometryBase)%16)throw std::invalid_argument("foreign shadow geometry");
        const auto i=(token-geometryBase)/16;if(i>=bindings_.geometry_flags.size())throw std::out_of_range("shadow geometry index");return i;
    }
    const ActorUserDataArray& Array(std::uint32_t token)const{
        if(token<arrayBase || (token-arrayBase)%16)throw std::invalid_argument("foreign shadow user-data array");
        const auto [g,a]=arrays_.at((token-arrayBase)/16);return bindings_.geometry_user_data->at(g).at(a);
    }
public:
    Flags(ActorRenderBindings& bindings,ShadowHookNames& names):bindings_(bindings),names_(names){
        if(!bindings.geometry_user_data || bindings.geometry_user_data->size()!=bindings.geometry_flags.size() || bindings.geometry_flags.size()!=bindings.geometry_materials.size())
            throw std::invalid_argument("original shadow geometry/user-data metadata missing");
        items_.resize(bindings.geometry_flags.size());
        for(std::size_t g=0;g<items_.size();++g)for(std::size_t a=0;a<bindings.geometry_user_data->at(g).size();++a){
            if(arrays_.size()>0x100000)throw std::length_error("shadow user-data identity range exceeded");
            items_[g].push_back(arrayBase+static_cast<std::uint32_t>(arrays_.size())*16);arrays_.emplace_back(g,a);
        }
        for(const auto& atomic:bindings.atomics)if(atomic.geometry>=items_.size())throw std::out_of_range("shadow atomic geometry");
    }
    void Run(bool after){
        struct ResetTemporary {
            Flags& owner;
            ~ResetTemporary(){owner.query_.clear();owner.temporary_=false;}
        } reset{*this};
        for(std::size_t i=0;i<bindings_.atomics.size();++i){const auto id=atomicBase+static_cast<std::uint32_t>(i)*32;
            if(after)(void)CameraAtomicUserData::SetUnmatchedFlags(id,*this);
            else (void)CameraAtomicUserData::ClearUnmatchedFlags(id,*this);
        }
    }
    std::uint32_t ReadWord(std::uint32_t address)override{
        if(address>=arrayBase+4 && (address-arrayBase)%16==4)return Array(address-4).format;
        if(address>=geometryBase+8 && address<arrayBase && (address-geometryBase)%16==8)return bindings_.geometry_flags.at(Geometry(address-8));
        if(address>=atomicBase+24 && address<geometryBase && (address-atomicBase)%32==24){
            const auto i=(address-atomicBase)/32;return geometryBase+bindings_.atomics.at(i).geometry*16;
        }
        throw std::invalid_argument("unsupported shadow callback read");
    }
    void WriteWord(std::uint32_t address,std::uint32_t value)override{
        if(address<geometryBase+8 || (address-geometryBase)%16!=8)throw std::invalid_argument("unsupported shadow callback write");
        bindings_.geometry_flags.at(Geometry(address-8))=value;
    }
    std::int32_t UsedCount(std::uint32_t geometry)override{return static_cast<std::int32_t>(items_.at(Geometry(geometry)).size());}
    std::uint32_t GetItem(std::uint32_t geometry,std::int32_t index)override{return items_.at(Geometry(geometry)).at(static_cast<std::size_t>(index));}
    std::uint32_t GetText(std::uint32_t item,std::int32_t index)override{text_=Array(item).strings.at(static_cast<std::size_t>(index));return 1;}
    std::uint32_t InitializeString(std::uint32_t text)override{
        if(text!=1 || temporary_)throw std::logic_error("invalid shadow temporary text lifetime");
        query_=text_;temporary_=true;return 2;
    }
    void LowercaseString(std::uint32_t token)override{
        if(token!=2 || !temporary_)throw std::invalid_argument("foreign shadow temporary string");
        for(auto& c:query_)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::uint32_t GetClumpManager()override{return 3;}
    std::uint32_t FindClump(std::uint32_t manager,std::uint32_t token)override{
        if(manager!=3 || token!=2 || !temporary_)throw std::invalid_argument("foreign shadow hook lookup");
        return names_.Matches(query_)?1:0;
    }
    void CleanupString(std::uint32_t token)override{
        if(token!=2 || !temporary_)throw std::invalid_argument("foreign shadow temporary cleanup");
        query_.clear();temporary_=false;
    }
};
}
struct ActorShadowFlags::Impl {
    Flags runtime;
    Impl(Actor& actor,ShadowHookNames& names):runtime(Bindings(actor),names){}
    static ActorRenderBindings& Bindings(Actor& actor){
        if(!actor.render_bindings)throw std::invalid_argument("original shadow render bindings missing");
        return *actor.render_bindings;
    }
};
ActorShadowFlags::ActorShadowFlags(Actor& actor,ShadowHookNames& names):impl_(std::make_unique<Impl>(actor,names)){}
ActorShadowFlags::~ActorShadowFlags()=default;
void ActorShadowFlags::Update(bool after){impl_->runtime.Run(after);}
void UpdateActorShadowFlags(Actor& actor,ShadowHookNames& names,bool after){
    if(!actor.render_bindings)throw std::invalid_argument("original shadow render bindings missing");
    Flags runtime(*actor.render_bindings,names);runtime.Run(after);
}
}
