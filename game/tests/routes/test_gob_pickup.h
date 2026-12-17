#pragma once

#include "core/session/game_session.h"

#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class TestGobPickup {
    using Counts = std::map<std::uint32_t,std::int64_t>;
    struct Snapshot {
        std::uint32_t uses{},visible{},active{};
        Counts properties,equipment;
        std::int64_t money{};
    };
    std::optional<Snapshot> before_,after_;
    Counts properties_,equipment_;
    std::int64_t money_{};

    static const BinaryXmlNode* Child(const BinaryXmlNode& node,std::string_view name){
        const auto it=std::find_if(node.children.begin(),node.children.end(),[&](const auto& child){return child.name==name;});
        return it==node.children.end()?nullptr:&*it;
    }
    static std::int32_t Int(const BinaryXmlNode& node,std::string_view name,std::int32_t fallback=0){
        const auto* value=node.FindAttribute(name);
        return value?std::bit_cast<std::int32_t>(value->ToInt(std::bit_cast<std::uint32_t>(fallback))):fallback;
    }
    static std::int64_t Count(const Counts& counts,std::uint32_t id){
        const auto found=counts.find(id);
        return found==counts.end()?0:found->second;
    }
    static bool Received(const Counts& expected,const Counts& before,const Counts& after){
        return std::all_of(expected.begin(),expected.end(),[&](const auto& entry){
            return Count(after,entry.first)-Count(before,entry.first)==entry.second;
        });
    }
    static void WriteObject(std::ostream& out,const std::optional<Snapshot>& value){
        if(!value){out<<"null";return;}
        out<<"{\"uses\":"<<value->uses<<",\"visible\":"<<value->visible<<",\"active\":"<<value->active<<'}';
    }
    static void WriteDeltas(std::ostream& out,const Counts& expected,const Counts& before,const Counts& after){
        auto ids=expected;
        for(const auto& [id,count]:before)if(count!=Count(after,id))ids.try_emplace(id,0);
        for(const auto& [id,count]:after)if(count!=Count(before,id))ids.try_emplace(id,0);
        out<<'[';bool first=true;
        for(const auto& [id,quantity]:ids){
            if(!first)out<<',';
            first=false;
            const auto old=Count(before,id),now=Count(after,id);
            out<<"{\"id\":"<<id<<",\"before\":"<<old<<",\"after\":"<<now
               <<",\"delta\":"<<(now-old)<<",\"expected_delta\":"<<quantity<<'}';
        }
        out<<']';
    }
public:
    void Start(const portable::ChapterHost& host,const portable::SceneObjectState& object){
        const auto& gobs=host.arena->catalog.gobs;
        const auto found=std::find_if(gobs.begin(),gobs.end(),[&](const auto& gob){return gob.name==object.name;});
        if(found==gobs.end())throw std::logic_error("pickup GOB lacks original record");
        const auto& root=found->config.Root();
        const auto* params=root.name=="PAL4-GameObject-Parameters"?&root:Child(root,"PAL4-GameObject-Parameters");
        if(params && object.type==7){
            if(const auto* item=Child(*params,"PAL4_GameObject-getItem")){
                const auto prop=Int(*item,"PAL4_GameObject-getItem-PropID"),equip=Int(*item,"PAL4_GameObject-getItem-EquipID");
                const auto quantity=Int(*item,"PAL4_GameObject-getItem-num",1);
                if(prop>0 && quantity>0)properties_[static_cast<std::uint32_t>(prop)]=quantity;
                else if(prop<=0 && equip>0)equipment_[static_cast<std::uint32_t>(equip)]=1;
            }
        }
        if(params && object.type==5){
            const auto* machine=Child(*params,"PAL4_GameObject-machine");
            if(machine)for(const auto& condition:machine->children){
                if(condition.name!="PAL4_GameObject-machine-condition")continue;
                const auto id=Int(condition,"PAL4_GameObject-machine-propid",-1);
                const auto count=Int(condition,"PAL4_GameObject-machine-propnum");
                if(id>0 && count>0)properties_[static_cast<std::uint32_t>(id)]-=count;
            }
            const auto* tasks=machine?Child(*machine,"PAL4_GameObject-machine-tasks"):nullptr;
            if(tasks)for(const auto& task:tasks->children){
                const auto type=Int(task,"PAL4_GOMTask_type");
                if(type==9){money_+=Int(task,"PAL4_GOMTask_getitem_money");continue;}
                const auto id=Int(task,"PAL4_GOMTask_getitem_id");
                const auto quantity=Int(task,"PAL4_GOMTask_getitem_num",1);
                if(id<=0 || quantity<=0)continue;
                if(type==7)properties_[static_cast<std::uint32_t>(id)]+=quantity;
                if(type==8)equipment_[static_cast<std::uint32_t>(id)]+=quantity;
            }
        }
        Observe(host,object);
        before_=after_;
    }
    void Observe(const portable::ChapterHost& host,const portable::SceneObjectState& object){
        if(!host.inventory || !host.player_equipment)throw std::logic_error("pickup verification requires live stock owners");
        Snapshot value;value.uses=object.uses;value.visible=object.visible;value.active=object.active;
        for(const auto& record:host.inventory->Records())value.properties[record.id]+=record.count;
        for(const auto& instance:host.player_equipment->Instances())++value.equipment[instance.definition];
        value.money=host.inventory->Money();
        after_=std::move(value);
    }
    bool RequiresItems()const{
        return std::any_of(properties_.begin(),properties_.end(),[](const auto& entry){return entry.second<0;});
    }
    bool Applied()const{
        return before_ && after_ && (!properties_.empty() || !equipment_.empty() || money_!=0) &&
            after_->uses<before_->uses && Received(properties_,before_->properties,after_->properties) &&
            Received(equipment_,before_->equipment,after_->equipment) && after_->money-before_->money==money_;
    }
    void Write(const std::filesystem::path& path,std::string_view name,std::string_view scene,bool sent,std::string_view boundary)const{
        std::ofstream out(path,std::ios::trunc);
        const Counts empty;
        out<<"{\"object\":"<<std::quoted(name)<<",\"scene\":"<<std::quoted(scene)
           <<",\"input_sent\":"<<(sent?"true":"false")<<",\"applied\":"<<(sent && Applied()?"true":"false")
           <<",\"boundary\":"<<std::quoted(boundary)<<",\"before\":";
        WriteObject(out,before_);
        out<<",\"after\":";
        WriteObject(out,after_);
        out<<",\"properties\":";
        WriteDeltas(out,properties_,before_?before_->properties:empty,after_?after_->properties:empty);
        out<<",\"equipment\":";
        WriteDeltas(out,equipment_,before_?before_->equipment:empty,after_?after_->equipment:empty);
        const auto old_money=before_?before_->money:0, new_money=after_?after_->money:0;
        out<<",\"money\":{\"before\":"<<old_money<<",\"after\":"<<new_money<<",\"expected_delta\":"<<money_<<'}';
        out<<"}\n";
        if(!out)throw std::runtime_error("pickup verification receipt write failed");
    }
};
}
