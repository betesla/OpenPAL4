#pragma once
#include "core/mods/field_services.h"
#include "core/mods/frame_control_file.h"

namespace pal4::mods::field {
using controls::Check;
using controls::Fields;
using controls::Document;
inline unsigned Number(const Document& n,unsigned lo,unsigned hi) {
    Check(n.is_number_unsigned() && n>=lo && n<=hi,"field service integer out of range");
    return n.get<unsigned>();
}
inline std::string Label(const Document& text,unsigned limit=24) {
    auto s=text.get<std::string>();
    Check(!s.empty() && s.size()<=limit &&
          std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32 || c=='<' || c=='>';}),
          "invalid field service label");
    return s;
}
template<class Reader>
Policy Read(const Document& lock,Reader read) {
    Policy result;
    auto& c=result.catalog;
    const auto& resources=lock.at("resources");
    const auto& packages=lock.at("packages");
    auto doc=[&](const std::string& key,const char* schema)->Document{
        const auto owner=resources.at(key).get<std::string>();
        auto d=Document::parse(read(key,owner));
        Number(d.at(schema),1,1);
        return d;
    };
    if(resources.contains("trade/catalog") || resources.contains("skills/respec"))
        Check(lock.at("saveBranch").get<std::string>().size()==64,"field service requires isolated save branch");
    if(resources.contains("skills/respec")){
        const Document d=doc("skills/respec","format");
        Fields(d,{"format","schools","position","title","prompt","success","failure","ledgerOnly"});
        auto& r=result.respec;
        r.ledgerOnly=d.value("ledgerOnly",false);
        const auto& schools=d.at("schools");
        Check(schools.is_array() && !schools.empty() && schools.size()<=5,"invalid respec schools");
        for(auto& i:schools){
            auto bit=1u<<Number(i,0,4);
            Check(!(r.schools&bit),"duplicate respec school");
            r.schools|=bit;
        }
        auto& pos=d.at("position");
        Check(pos.is_array() && pos.size()==2,"invalid respec position");
        r.position={float(Number(pos[0],0,670)),float(Number(pos[1],0,558))};
        r.title=Label(d.at("title"));r.prompt=Label(d.at("prompt"),160);
        r.success=Label(d.at("success"),60);r.failure=Label(d.at("failure"),60);
    }
    if(resources.contains("trade/catalog")){
        auto owner=resources.at("trade/catalog").get<std::string>();
        const Document d=doc("trade/catalog","format");
        Fields(d,{"format","modes","pages","flags","automatic","close","empty","extraLimit","batchLabels","physicalShopBaseline"});
        if(d.contains("extraLimit"))c.extraLimit=Number(d.at("extraLimit"),1,1024);
        c.physicalShopBaseline=d.value("physicalShopBaseline",false);
        if(d.contains("batchLabels")){
            const auto& labels=d.at("batchLabels");
            Check(d.contains("extraLimit") && labels.is_array() && labels.size()==2,"batch labels require a batch size and two captions");
            c.previousBatch=Label(labels.at(0),15);c.nextBatch=Label(labels.at(1),15);
        }
        c.close=Label(d.at("close"));c.empty=Label(d.at("empty"),60);
        c.automatic=d.at("automatic").get<bool>();
        Check(d.at("flags").is_object() && d.at("flags").size()<=48,"invalid trade flags");
        for(auto& [name,v]:d.at("flags").items())c.flags[controls::Token(name)]=Number(v,1,47);
        for(auto& [name,_]:packages.items())c.active.insert(name);
        auto& modes=d.at("modes");
        Check(modes.is_array() && !modes.empty() && modes.size()<=2,"invalid trade modes");
        std::set<unsigned> digits;
        for(auto& m:modes){
            Fields(m,{"title","digit","full","enabledBy"});
            Mode mode{Label(m.at("title")),Number(m.at("digit"),1,9),m.at("full").get<bool>()};
            Check(digits.insert(mode.digit).second,"duplicate trade chord");
            if(m.contains("enabledBy") && !lock.at("settings").at(owner).at(controls::Token(m.at("enabledBy"))).get<bool>())continue;
            c.modes.push_back(std::move(mode));
        }
        const auto& pages=d.at("pages");
        Check(pages.is_array() && !pages.empty() && pages.size()<=11,"invalid trade pages");
        for(auto& p:pages){
            Fields(p,{"title","group","source","offers","fullOnly"});
            Page page;
            page.title=Label(p.at("title"));page.group=Number(p.at("group"),0,2);
            page.fullOnly=p.value("fullOnly",false);
            auto stock=p.at("source").get<std::string>();
            if(stock=="table"){
                const auto& rows=p.at("offers");
                Check(rows.is_array() && !rows.empty() && rows.size()<=1024,"invalid offer list");
                std::set<unsigned> ids;
                for(auto& r:rows){
                    Check(r.is_array() && r.size()==4,"expected [item,story,slot,value]");
                    Offer o{{page.group,Number(r[0],1,2147483647)},Number(r[1],0,2147483647),
                             Number(r[2],0,47),Number(r[3],0,2147483647),{}};
                    Check(ids.insert(o.key.second).second,"duplicate trade item");
                    page.offers.push_back(o);c.covered.insert(o.key);
                }
            }else{
                Check(!p.contains("offers"),"non-table page has offers");
                if(stock=="sell" && page.group<2)page.source=Stock::Sale;
                else if(stock=="additions")page.source=Stock::Additions;
                else throw std::invalid_argument("unknown or unsupported trade source");
            }
            c.pages.push_back(std::move(page));
        }
    }
    std::map<Key,Offer> manual;
    for(auto& [key,owner]:resources.items()){
        if(!key.starts_with("trade/supply/"))continue;
        controls::Token(key.substr(13));
        const Document d=doc(key,"schema");
        Fields(d,{"schema","goods"});
        auto& goods=d.at("goods");
        Check(goods.is_array() && goods.size()<=256,"invalid supplemental goods");
        for(auto& g:goods){
            Fields(g,{"shelf","item_id","requires_mod","unlock"});
            auto kind=g.at("shelf").get<std::string>();
            unsigned group=kind=="equipment"?0:kind=="items"?1:kind=="recipes"?2:3;
            Check(group<3,"unknown trade shelf");
            Offer o;
            o.key={group,Number(g.at("item_id"),1,2147483647)};
            if(g.contains("requires_mod"))o.dependency=controls::Token(g.at("requires_mod"));
            if(g.contains("unlock")){
                auto& unlock=g.at("unlock");
                Fields(unlock,{"main_progress_at_least","completion_flag"});
                Check(!unlock.empty(),"empty unlock condition");
                if(unlock.contains("main_progress_at_least"))o.main=Number(unlock.at("main_progress_at_least"),0,2147483647);
                if(unlock.contains("completion_flag")){
                    auto name=controls::Token(unlock.at("completion_flag"));
                    if(resources.contains("trade/catalog")){
                        if(!c.flags.contains(name))o.unknownFlag=true;
                        else{o.slot=c.flags.at(name);o.minimum=1;}
                    }
                }
            }
            auto& target=key=="trade/supply/manual"?manual:c.additions;
            Check(target.size()<1024 && target.emplace(o.key,o).second,"duplicate supplemental goods; choose a single provider");
        }
    }
    for(auto& [key,o]:manual)c.additions[key]=o;
    Check(c.additions.size()<=1024,"too many supplemental goods");
    return result;
}
} // namespace pal4::mods::field
