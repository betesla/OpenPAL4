#include "core/scene/machine_reward_runtime.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/inventory/inventory.h"
#include "core/inventory/equipment_inventory.h"
#include "core/base/game_text_format.h"
#include <bit>
#include <map>
#include <stdexcept>
#include <utility>
namespace pal4::portable {
namespace {void Require(bool b,const char* text){if(!b)throw std::logic_error(text);}}
struct MachineRewardRuntime::Impl {
    ObjectMemory& memory;TaskStateViews& views;Inventory& inventory;EquipmentInventory& equipment;MachineRewardServices services;
    GomTaskBase base;std::map<std::uint32_t,std::string> texts;std::uint32_t next{1},format{},window{};
    Impl(ObjectMemory& m,TaskStateViews& v,ScriptObjectTaskRuntime& t,Inventory& i,EquipmentInventory& e,MachineRewardServices s):memory(m),views(v),inventory(i),equipment(e),services(std::move(s)),base(t){
        Require(services.has_item&&services.has_equipment&&services.item_name&&services.equipment_name&&services.game_string&&services.play_sound&&services.create_hint&&services.show_hint&&services.hint_visible&&services.retire_task,"incomplete Machine reward services");
    }
};
MachineRewardRuntime::MachineRewardRuntime(ObjectMemory& m,TaskStateViews& v,ScriptObjectTaskRuntime& t,Inventory& i,EquipmentInventory& e,MachineRewardServices s):impl_(std::make_unique<Impl>(m,v,t,i,e,std::move(s))){}
MachineRewardRuntime::~MachineRewardRuntime()=default;
void MachineRewardRuntime::BaseConstruct(std::uint32_t p){(void)impl_->base.Construct(impl_->views.TaskStateAt(p));}
std::uint32_t MachineRewardRuntime::BaseDestruct(std::uint32_t p){return impl_->base.Destroy(impl_->views.TaskStateAt(p));}
void MachineRewardRuntime::FreeMemory(std::uint32_t p){impl_->services.retire_task(p);}
std::uint32_t MachineRewardRuntime::ReadWord(std::uint32_t p){return impl_->memory.ReadDword(p);}
std::uint8_t MachineRewardRuntime::ReadByte(std::uint32_t p){return impl_->memory.ReadByte(p);}
void MachineRewardRuntime::WriteWord(std::uint32_t p,std::uint32_t v){impl_->memory.WriteDword(p,v);}
void MachineRewardRuntime::WriteByte(std::uint32_t p,std::uint8_t v){impl_->memory.WriteByte(p,v);}
std::uint32_t MachineRewardRuntime::BeginText(){auto& s=*impl_;Require(s.next&&s.texts.size()<1024,"Machine reward text budget");const auto id=s.next++;s.texts.emplace(id,std::string{});return id;}
void MachineRewardRuntime::ReleaseText(std::uint32_t p){Require(impl_->texts.erase(p)==1,"foreign Machine reward text");}
bool MachineRewardRuntime::HasItem(std::uint32_t id){return impl_->services.has_item(id);}
bool MachineRewardRuntime::HasEquipment(std::uint32_t id){return impl_->services.has_equipment(id);}
std::string_view MachineRewardRuntime::ItemName(std::uint32_t id){return impl_->services.item_name(id);}
std::string_view MachineRewardRuntime::EquipmentName(std::uint32_t id){return impl_->services.equipment_name(id);}
void MachineRewardRuntime::GrantItem(std::uint32_t id,std::uint32_t amount){impl_->inventory.Add(id,std::bit_cast<std::int32_t>(amount));}
void MachineRewardRuntime::GrantEquipment(std::uint32_t id){(void)impl_->equipment.Acquire(id);}
void MachineRewardRuntime::AddMoney(std::uint32_t amount){(void)impl_->inventory.AdjustMoney(std::bit_cast<std::int32_t>(amount));}
std::string_view MachineRewardRuntime::GameString(std::uint32_t id){impl_->format=id;return impl_->services.game_string(id);}
void MachineRewardRuntime::FormatText(std::uint32_t p,std::string_view format,std::string_view name,std::uint32_t amount){
    auto& s=*impl_;if(s.format==0xfb)s.texts.at(p)=FormatGameTextQuantity(format,name,std::bit_cast<std::int32_t>(amount));
    else if(s.format==0xc2)s.texts.at(p)=FormatGameTextInteger(format,std::bit_cast<std::int32_t>(amount));
    else throw std::logic_error("unsupported Machine reward format");
}
void MachineRewardRuntime::AppendText(std::uint32_t p,std::uint32_t from){impl_->texts.at(p).append(impl_->texts.at(from));}
void MachineRewardRuntime::PlaySound(std::string_view path){impl_->services.play_sound(path);}
std::uint32_t MachineRewardRuntime::CreateHintWindow(){return impl_->window=impl_->services.create_hint();}
void MachineRewardRuntime::ShowHint(std::uint32_t window,std::uint32_t text,float x,float y,float duration,bool first,bool second){Require(window&&window==impl_->window,"foreign Machine reward hint");impl_->services.show_hint(window,impl_->texts.at(text),x,y,duration,first,second);}
bool MachineRewardRuntime::HintVisible(std::uint32_t window){Require(window&&window==impl_->window,"foreign Machine reward hint state");return impl_->services.hint_visible(window);}
std::size_t MachineRewardRuntime::LiveTextBuffers()const{return impl_->texts.size();}
}
