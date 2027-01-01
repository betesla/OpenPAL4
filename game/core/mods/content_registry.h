#pragma once
#include "story_patch.h"

namespace pal4::story {
struct Registry {
    using Key=std::pair<std::string,std::string>;
    std::map<Key,Json> rooms,enemies;
    static void Point(const Json& point) {
        Require(point.is_array() && point.size()==3,"expected a three-coordinate point");
        for(const auto& x:point)
            Require(x.is_number() && std::abs(x.get<double>())<=1e7,"invalid coordinate");
    }
    static int Row(const Json& record) {
        int id=Integer(record.at("id")),base=Integer(record.at("base"));
        Require(id>0 && base>0 && id!=base,"expected distinct positive record IDs");
        if(record.contains("fields")){
            const auto& edits=record.at("fields");
            Require(edits.is_object() && edits.size()<=256,"invalid fields");
            for(const auto& [name,v]:edits.items()){
                Name(name);
                Require(name!="ID" && name!="MONSTER_ID" &&
                        ((v.is_string() && v.get_ref<const std::string&>().size()<=1024 &&
                          v.get_ref<const std::string&>().find(char(0))==std::string::npos) ||
                         (v.is_number() && std::abs(v.get<double>())<=4294967295.0)),"invalid field "+name);
                if(name=="MA_MODEL")Name(v);
            }
        }
        return id;
    }
    void add(const std::string& owner,const Json& doc) {
        Fields(doc,{"format","rooms","enemies"});
        Require(Integer(doc.at("format"))==1 && doc.size()>1,"invalid registry");
        for(const auto& section:{"rooms","enemies"}) {
            if(!doc.contains(section))continue;
            const auto& list=doc.at(section);
            Require(list.is_object() && !list.empty() && list.size()<=128,"invalid content list");
            for(const auto& [key,record]:list.items()) {
                Key identity{owner,Name(key)};
                if(std::string_view(section)=="rooms"){
                    Fields(record,{"world","room","spawn","actors","camera","geometry"});
                    if(record.contains("geometry"))Name(record.at("geometry"));
                    Name(record.at("world"));Name(record.at("room"));
                    if(record.contains("camera"))Name(record.at("camera"));
                    if(record.contains("spawn"))Point(record.at("spawn"));
                    if(record.contains("actors")){
                        const auto& actors=record.at("actors");
                        Require(actors.is_array() && actors.size()<=32,"invalid actors");
                        std::set<std::string> names;
                        for(const auto& a:actors){
                            Fields(a,{"model","position","yaw","id","visible","object","variant","scale","rotation"});
                            if(a.contains("id"))Require(names.insert(Name(a.at("id"))).second,"duplicate actor");
                            (void)a.value("visible",true);(void)a.value("object",false);
                            if(a.contains("variant"))Name(a.at("variant"));
                            if(a.contains("rotation"))Point(a.at("rotation"));
                            Require(a.value("scale",1.)>0 && a.value("scale",1.)<=100,"invalid actor scale");
                            Name(a.at("model")); Point(a.at("position"));
                            Require(std::abs(a.value("yaw",0.0))<=360,"invalid yaw");
                        }
                    }
                    Require(rooms.emplace(identity,record).second,"duplicate room");
                } else {
                    Fields(record,{"id","base","fields","skills"});
                    Row(record);
                    if(record.contains("skills")){
                        const auto& skills=record.at("skills");
                        Require(skills.is_array() && skills.size()<=64,"invalid skills");
                        std::set<std::pair<std::string,int>> ids;
                        for(const auto& skill:skills){
                            Fields(skill,{"table","id","base","fields"});
                            const auto table=Name(skill.at("table"));
                            Require(table=="Skill" || table=="Magic" || table=="Stunt","unknown skill table");
                            Require(ids.emplace(table,Row(skill)).second,"duplicate skill");
                        }
                    }
                    Require(enemies.emplace(identity,record).second,"duplicate enemy");
                }
            }
        }
    }
};
}
