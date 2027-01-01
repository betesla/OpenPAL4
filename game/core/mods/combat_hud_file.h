#pragma once
#include "core/mods/combat_hud.h"
#include "core/mods/frame_control_file.h"

namespace pal4::mods::hud {
template<class Reader> Layout Read(const controls::Document& lock,Reader reader){
    using namespace controls;
    Layout result;
    const auto& resources=lock.at("resources");
    for(const auto& [key,id]:resources.items()){
        if(!key.starts_with("combat/hud/"))continue;
        const auto owner=id.get<std::string>();
        Check(key=="combat/hud/monsters" || key=="combat/hud/party","expected combat/hud/monsters or combat/hud/party");
        const std::string text=reader(key,owner);
        Check(!text.empty() && text.size()<=8192,"invalid combat HUD document length");
        const Document doc=Document::parse(text);
        Fields(doc,{"format","overhead","tooltip","statuses","order","statusOrder","columns","rows"});
        Check(doc.at("format").is_number_integer() && doc.at("format")==1,"unknown combat HUD version");
        auto flag=[&](const char* name){
            const auto& v=doc.at(name);
            if(v.is_boolean())return v.get<bool>();
            const auto setting=Token(v);
            const Document& options=lock.at("settings").at(owner);
            Check(options.contains(setting) && options.at(setting).is_boolean(),
                  "combat HUD requires boolean setting "+owner+"."+setting);
            return options.at(setting).get<bool>();
        };
        Panel p;
        p.overhead=flag("overhead");
        p.tooltip=flag("tooltip");
        Check(!p.tooltip || key=="combat/hud/monsters","native monster tooltip requires monster side");
        p.statuses=doc.value("statuses",true);
        if(doc.contains("columns")){
            const auto& v=doc.at("columns");
            Check(v.is_number_integer() && v>0 && v<=6,"invalid status column count");
            p.columns=v.get<unsigned>();
        }
        const auto order=doc.value("order","stage");
        if(order=="near")p.order=Order::NearFirst;
        else if(order=="far")p.order=Order::FarFirst;
        else if(order=="lowHealth")p.order=Order::LowHealth;
        else Check(order=="stage","invalid combat HUD actor order");
        const auto icons=doc.value("statusOrder","source");
        if(icons=="id")p.iconOrder=IconOrder::Ascending;
        else if(icons=="timed")p.iconOrder=IconOrder::TimedFirst;
        else Check(icons=="source","invalid combat HUD status order");
        const auto& rows=doc.at("rows");
        Check(rows.is_array() && !rows.empty() && rows.size()<=3,"expected 1..3 combat HUD rows");
        for(const auto& r:rows){
            Fields(r,{"field","label","color"});
            Row row{};
            const auto field=Token(r.at("field")),color=Token(r.at("color"));
            if(field=="hp")row.field=Field::Health;
            else if(field=="rage")row.field=Field::Rage;
            else if(field=="mp")row.field=Field::Spirit;
            else throw std::invalid_argument("unknown combat HUD field "+field);
            if(color=="red")row.track="hong";
            else if(color=="blue")row.track="lan";
            else if(color=="yellow")row.track="huang";
            else throw std::invalid_argument("unknown combat HUD color "+color);
            row.label=r.at("label").get<std::string>();
            Check(!row.label.empty() && row.label.size()<=24 &&
                  std::none_of(row.label.begin(),row.label.end(),[](unsigned char c){return c<32 || c=='<' || c=='>';}),
                  "expected plain combat HUD label");
            for(const auto& old:p.rows)Check(old.field!=row.field,"duplicate combat HUD row");
            p.rows.push_back(std::move(row));
        }
        (key=="combat/hud/monsters"?result.monsters:result.party)=std::move(p);
    }
    return result;
}
} // namespace pal4::mods::hud
