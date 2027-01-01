#include "wardrobe_layers.h"
#pragma once
#include "../../core/mods/wardrobe.h"
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace pal4::mods::wardrobe {
// The CPK reader accepts either ASCII case; mounted PALActor keys are lowercase.
// This is a single model component, never an archive path.
inline std::string modelKey(std::string model) {
    if(model.empty() || model.size()>64)throw std::invalid_argument("Invalid actor model length");
    for(char& c:model) {
        if(c>='A' && c<='Z')c=char(c+'a'-'A');
        if(!(c>='a' && c<='z') && !(c>='0' && c<='9') && c!='_' && c!='-')
            throw std::invalid_argument("Invalid actor model character");
    }
    return model;
}
// Game-thread only. Construct the entire candidate before publishing it to the
// actor reader. No library discovery, VM loading, I/O or persistence here.
class Session {
    std::shared_ptr<const Library> library_;
    std::map<std::string,std::string> bytes_;
    std::map<std::string,Json> originalShadows_;
    Json plans_=Json::object();
    std::map<std::pair<std::string,std::string>,std::string> extra_;
public:
    Session(std::shared_ptr<const Library> library,const std::vector<Grant>& grants,const Json& selections)
        :Session(std::move(library),grants,selections,Json::object()){}
    Session(std::shared_ptr<const Library> library,const std::vector<Grant>& grants,const Json& selections,const Json& policy)
        :library_(std::move(library)) {
        if(!library_ || !selections.is_array() || selections.size()>256)
            fail("wardrobe.selection","","selections","Invalid selection set");
        plans_=layers::plan(*library_,selections,policy);
        for(const auto& item:selections) {
            auto key=item.at("resource").get<std::string>();
            auto data=restore(*library_,grants,item);
            const auto actor=item.at("actor").get<std::string>();
            if(key=="actors/palactor/"+actor+"/"+actor+".dff") {
                const auto& m=library_->at(item.at("package").get<std::string>()).manifest;
                if(m.contains("originalActorShadow") && m.at("originalActorShadow").contains(actor)) {
                    const auto value=m.at("originalActorShadow").at(actor);
                    if(!value.is_object() || value.size()!=2 || !value.contains("body") || !value.contains("shadow"))
                        fail("actor.original",item.at("package").get<std::string>(),actor,"Invalid original actor contract");
                    for(const auto* field:{"body","shadow"}) {
                        if(!value.at(field).is_string())fail("actor.original",item.at("package").get<std::string>(),actor,"Invalid digest");
                        const auto hash=value.at(field).get<std::string>();
                        if(hash.size()!=64 || hash.find_first_not_of("0123456789abcdef")!=hash.npos)
                            fail("actor.original",item.at("package").get<std::string>(),actor,"Invalid digest");
                    }
                    originalShadows_[actor]=value;
                    if(plans_.contains(actor) && plans_.at(actor).at("base").at("owner")!=item.at("package")){
                        const auto extra=std::make_pair(item.at("package").get<std::string>(),key);
                        if(!extra_.emplace(extra,std::move(data)).second)
                            fail("wardrobe.conflict",extra.first,key,"Duplicate component");
                        continue;
                    }
                }
            }
            if(!bytes_.emplace(key,std::move(data)).second)
                fail("wardrobe.conflict",item.value("package",std::string{}),key,"Duplicate selected resource");
        }
    }
    const Json& plans()const{return plans_;}
    std::vector<std::uint8_t> extra(const std::string& owner,std::string_view member)const{
        auto key=std::string("actors/palactor/")+fold(member);
        std::replace(key.begin(),key.end(),'\\','/');
        const auto& data=extra_.at({owner,key});
        return {data.begin(),data.end()};
    }
    Json originalShadow(std::string_view model) const {
        auto it=originalShadows_.find(std::string(model));return it==originalShadows_.end()?Json(nullptr):it->second;
    }
    std::optional<std::vector<std::uint8_t>> actor(std::string_view member) const {
        std::string key="actors/palactor/";
        for(char c:member)key+=c=='\\'?'/':(c>='A'&&c<='Z'?char(c+'a'-'A'):c);
        const auto it=bytes_.find(key);
        if(it==bytes_.end())return {};
        return std::vector<std::uint8_t>(it->second.begin(),it->second.end());
    }
};
}
