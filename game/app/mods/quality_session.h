#pragma once
#include "ui/game/ui_i18n.h"
#include "app/mods/content_provider.h"
#include "app/mods/dev_provider.h"
#include "core/mods/quality_contract.h"
#include "core/session/display_report.h"
#include <filesystem>
#include <fstream>
#include <ostream>
#include <optional>
#include <utility>

namespace pal4::mods::quality {
// Device-local choices are bound to the exact package and lock-supplied seed.
// Never overwrite ordinary VK graphics preferences or the installed profile.
class Session {
    using Rows=Policy::Rows;
    Policy policy;
    std::ostream& trace;
    std::optional<portable::quality::Bind> binding;
    std::filesystem::path config;
    Json local=Json::object();
    Rows choices;
    std::map<std::string,std::pair<std::string,std::string>> fields;
    static std::vector<std::string> levels(int max){
        std::vector<std::string> v;
        for(int i=10;i<=max*10;++i)
            v.push_back(std::to_string(i/10)+"."+std::to_string(i%10));
        return v;
    }
    void select(const Json& doc,Json& settings,const std::string& domain,const char* key,
                std::string label,std::vector<std::string> values,std::vector<std::string> labels={}){
        const auto field=doc.at(key).get<std::string>();
        const auto initial=settings.at(field).get<std::string>();
        if(std::find(values.begin(),values.end(),initial)==values.end())values.push_back(initial);
        auto value=local.at(domain).at("edits").value(field,initial);
        auto it=std::find(values.begin(),values.end(),value);
        if(it==values.end())it=std::find(values.begin(),values.end(),initial);
        settings[field]=*it;
        const auto id=std::string("VkQuality")+key;
        fields[id]={domain,field};
        choices.push_back({id,"Display",std::move(label),labels.empty()?values:labels,
                           static_cast<int>(it-values.begin()),true,true});
        values_[id]=std::move(values);
    }
    std::map<std::string,std::vector<std::string>> values_;
    void add(Rows& rows){
        for(auto item:choices){
            item.label=portable::i18n::Tr(item.label);
            for(auto& name:item.choices)
                if(name.starts_with("vkmod.") || name=="settings.val.off")name=portable::i18n::Tr(name);
            const auto replace=item.id=="VkQualityfilter"?"Anisotropy":
                               item.id=="VkQualityobjects"?"RenderDistance":nullptr;
            auto it=std::find_if(rows.begin(),rows.end(),[&](auto& o){return replace&&o.id==replace;});
            if(it==rows.end())rows.push_back(item);
            else *it=item;
        }
    }
    void save(const Rows& requested){
        auto proposed=choices;
        auto next=local;
        bool changed=false;
        for(auto& r:proposed){
            const auto it=std::find_if(requested.begin(),requested.end(),[&](auto& o){return r.id==o.id;});
            if(it==requested.end()||it->value==r.value)continue;
            const auto& [domain,key]=fields.at(r.id);
            next[domain]["edits"][key]=values_.at(r.id).at(it->value);
            r.value=it->value;
            changed=true;
        }
        if(!changed)return;
        auto tmp=config;tmp+=".tmp";
        if(std::filesystem::is_symlink(tmp)||std::filesystem::is_symlink(config))
            throw std::runtime_error("invalid local quality file");
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        out<<next.dump(2);out.close();
        if(!out)throw std::runtime_error("cannot save local quality file");
        std::filesystem::rename(tmp,config);
        local=std::move(next);
        choices=std::move(proposed);
    }
public:
    Session(const std::filesystem::path& user,std::ostream& log):trace(log),config(user/"mod-quality.json"){
        bool enabled=false;
        Json status;
        for(const auto* key:{"render/quality/output","render/quality/distance","render/quality/atlas","render/quality/viewport"}){
            const auto src=GetContent(key);
            if(!src)continue;
            if(!enabled){
                status=Json::parse(DevRequest(R"({"op":"status"})"));
                enabled=true;
                std::error_code ec;
                if(!std::filesystem::is_symlink(config,ec)&&std::filesystem::file_size(config,ec)<16384&&!ec){
                    std::ifstream f(config,std::ios::binary);
                    auto doc=Json::parse(f,nullptr,false);
                    if(doc.is_object())local=std::move(doc);
                }
            }
            const auto& lock=status.at("lock");
            require(status.at("generation")==src->generation&&lock.at("resources").at(key)==src->package);
            auto settings=lock.at("settings").value(src->package,Json::object());
            const auto doc=Json::parse(src->text);
            Policy validate;
            parse(validate,key,doc,settings,src->package,lock.at("resources"));
            if(!validate.viewport.pages.empty()){
                policy.viewport=std::move(validate.viewport);
                log<<"viewport pages="<<policy.viewport.pages.size()<<" images="<<policy.viewport.tiles.size()
                   <<" nearest="<<policy.viewport.nearest<<" 16:9="<<policy.viewport.exact
                   <<" responsive="<<policy.viewport.responsive<<std::endl;
            }else if(validate.tiles.empty()){
                auto& row=local[key];
                const Json seed={{"signer",src->author},{"owner",src->package},{"digest",src->digest},{"settings",settings}};
                if(!row.is_object()||!row.contains("seed")||row.at("seed")!=seed||
                   !row.contains("edits")||!row.at("edits").is_object())
                    row={{"seed",seed},{"edits",Json::object()}};
                else if(!std::all_of(row.at("edits").begin(),row.at("edits").end(),
                        [](const Json& x){return x.is_string();}))row["edits"]=Json::object();
                if(validate.samples){
                    select(doc,settings,key,"samples","vkmod.quality.msaa",{"off","2x","4x","8x"},{"settings.val.off","2×","4×","8×"});
                    select(doc,settings,key,"filter","vkmod.quality.af",{"off","2x","4x","8x","16x"},{"settings.val.off","2×","4×","8×","16×"});
                    select(doc,settings,key,"video","vkmod.quality.video",{"fit","fill_width_crop"},{"vkmod.quality.fit","vkmod.quality.fill"});
                }else{
                    select(doc,settings,key,"objects","vkmod.quality.objects",levels(6));
                    select(doc,settings,key,"far","vkmod.quality.far",levels(3));
                }
                parse(policy,key,doc,settings,src->package,lock.at("resources"));
            }else policy.tiles=std::move(validate.tiles);
            log<<"quality source="<<src->package<<" key="<<key<<" AF="<<policy.filter
               <<" MSAA="<<policy.samples<<" crop="<<policy.crop<<" objects="<<policy.object
               <<" far="<<policy.farScale<<" sprites="<<policy.tiles.size()<<std::endl;
        }
        if(enabled){
            policy.context=this;
            policy.add=[](void* s,Rows& rows){static_cast<Session*>(s)->add(rows);};
            policy.save=[](void* s,const Rows& rows){static_cast<Session*>(s)->save(rows);};
            binding.emplace(&policy);
        }
    }
    ~Session(){
        if(!policy.tiles.empty()||!policy.viewport.tiles.empty())try{
            trace<<"quality decoded crops="<<policy.decodedCrops<<std::endl;
        }catch(...){}
    }
    unsigned filter(unsigned initial)const{return policy.filter?policy.filter:initial;}
    template<class T> void overrideDisplay(T& display)const {
        if(!policy.samples)return;
        display={policy.samples,false,policy.crop};
        portable::displayReport={policy.samples,0,0,policy.crop,false};
    }
};
}
