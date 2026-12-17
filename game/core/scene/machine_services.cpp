#include "core/scene/machine_services.h"
#include "core/session/interaction_hints.h"
#include "media/audio/sound.h"
#include "core/base/game_text_format.h"
#include <bit>
#include <limits>
#include <stdexcept>

namespace pal4::portable {
MachineServices::MachineServices(Inventory& inventory,PlayerEquipment& equipment,
    const PropertyCatalog& properties,const EquipmentCatalog& equipment_catalog,
    const TextCatalog& text,InteractionHints& hints,SoundServices& sounds,
    std::function<void(std::uint32_t)> record_event)
    :inventory_(inventory),equipment_(equipment),properties_(properties),
     equipment_catalog_(equipment_catalog),text_(text),hints_(hints),sounds_(sounds),record_event_(std::move(record_event)){
    if(!record_event_)throw std::invalid_argument("Machine event progress owner missing");
}

SceneMachineBindings MachineServices::Bindings(){
    return {inventory_,equipment_.Stock(),*this,{
        [this](auto id){return properties_.contains(id);},
        [this](auto id){return equipment_catalog_.definitions.contains(id);},
        [this](auto id)->std::string_view{return properties_.at(id).name;},
        [this](auto id)->std::string_view{
            for(const auto& field:equipment_catalog_.definitions.at(id).fields)
                if(field.name=="EA_NAME")return std::get<std::string>(field.value);
            throw std::runtime_error("original equipment name absent");
        },
        [this](auto id)->std::string_view{return text_.at(id);},
        [this](std::string_view path){
            constexpr std::string_view prefix="gamedata\\PALSound\\",suffix=".wav";
            if(!path.starts_with(prefix) || !path.ends_with(suffix) || path.size()<=prefix.size()+suffix.size())
                throw std::invalid_argument("invalid Machine sound resource path");
            // Existing one-shot queue does not replace ScriptSound2d's handle.
            (void)sounds_.PlayUiSound(path.substr(prefix.size(),path.size()-prefix.size()-suffix.size()),1);
        },
        [this]{return hints_.CreateHintWindow();},
        [this](auto window,auto text,float x,float y,float d,bool a,bool b){hints_.InitializeHintWindow(window,text,x,y,d,a,b);},
        [this](auto window){
            if(window!=1)throw std::logic_error("foreign Machine hint window");
            return hints_.View().visible;
        },{}
    },[this](auto crc){record_event_(crc);}};
}
std::uint32_t MachineServices::MachineConfigNode(std::uint32_t){throw std::logic_error("Machine owner must resolve original config");}
std::uint32_t MachineServices::FindCondition(std::uint32_t,std::uint32_t){throw std::logic_error("Machine owner must traverse original config");}
std::int32_t MachineServices::ReadConditionInt(std::uint32_t,std::string_view,std::int32_t){throw std::logic_error("Machine owner must read original config");}
std::uint32_t MachineServices::FindInventoryItem(std::int32_t id,std::uint32_t type){
    if(type!=4)throw std::invalid_argument("Machine inventory lookup type");
    for(const auto& record:inventory_.Records())if(record.id==static_cast<std::uint32_t>(id)){
        if(record.sequence==std::numeric_limits<std::uint32_t>::max())throw std::overflow_error("Machine inventory identity exhausted");
        return record.sequence+1; // Zero remains the original absent sentinel.
    }
    return 0;
}
InventoryRecord MachineServices::Record(std::uint32_t token)const{
    const auto record=token?inventory_.FindSequence(token-1):std::nullopt;
    if(!record)throw std::logic_error("stale Machine inventory identity");
    return *record;
}
std::int32_t MachineServices::ItemCount(std::uint32_t token){return std::bit_cast<std::int32_t>(Record(token).count);}
bool MachineServices::CreateHintWindow(){
    // Inventory conditions are gated on this result. A transient arena
    // notice must not veto a deliberate machine interaction. Replace it
    // only after the requirement/consumption message is ready.
    return true;
}
std::string MachineServices::PropertyName(std::int32_t id){return properties_.at(static_cast<std::uint32_t>(id)).name;}
std::string MachineServices::InventoryItemName(std::uint32_t token){return properties_.at(Record(token).id).name;}
std::string MachineServices::FormatGameHint(std::uint32_t id,std::string_view name,std::int32_t count){
    const auto& format=text_.at(id);
    if(id==0xfa)return pal4::FormatGameTextInteger(format,count);
    if(id!=0xf7 && id!=0xf9)throw std::invalid_argument("Machine condition hint key");
    return pal4::FormatGameTextQuantity(format,name,count);
}
void MachineServices::RemoveInventoryItem(std::int32_t id,std::int32_t count){inventory_.Remove(static_cast<std::uint32_t>(id),count);}
void MachineServices::ShowHint(std::string_view text,float x,float y,float d,std::uint32_t a,std::uint32_t b){
    if(a!=0 || b!=1)throw std::logic_error("invalid Machine condition hint flags");
    hints_.ShowMessage(text,x,y,d);
}
} // namespace pal4::portable
