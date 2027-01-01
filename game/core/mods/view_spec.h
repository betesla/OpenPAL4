#pragma once
#include <nlohmann/json.hpp>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace pal4::mods {
// Same bounded contract for native preflight and the actual render-thread consumer.
// The carrier is a triangle list in rider-local coordinates, not executable code.
inline nlohmann::json ReadView(std::string_view key,std::string_view text) {
    using J=nlohmann::json;
    auto need=[&](bool ok){if(!ok)throw std::invalid_argument(std::string(key)+": invalid view resource");};
    need(text.size()<=2*1024*1024);
    auto v=J::parse(text);
    need(v.is_object() && v.contains("schema") && v.at("schema").is_number_integer() &&
         (v.at("schema")==1 || v.at("schema")==2 || v.at("schema")==3));
    const bool modern=v.at("schema")!=1;
    const bool provider=v.at("schema")==3;
    if(provider){
        need(v.at("director")=="director");
        const auto& bindings=v.at("bindings");
        need(bindings.is_array() && bindings.size()<=32);
        for(auto& binding:bindings){
            need(binding.is_object() && binding.size()<=3 && binding.contains("id") &&
                 (binding.contains("key") || binding.contains("touch")));
            auto name=binding.at("id").get<std::string>();
            need(!name.empty() && name.size()<=48);
            if(binding.contains("key"))need(binding.at("key").get<std::string>().size()<=48);
            if(binding.contains("touch")){
                auto& r=binding.at("touch");
                need(r.is_array() && r.size()==4);
                for(auto& x:r)need(x.is_number() && x>=0 && x<=1);
            }
        }
    }
    auto number=[&](const J& x,double low,double high){
        need(x.is_number() && std::isfinite(x.get<double>()) && x>=low && x<=high);
    };
    auto vector=[&](const J& xyz,double low,double high){
        need(xyz.is_array() && xyz.size()==3);
        for(const auto& n:xyz)number(n,low,high);
    };
    auto integer=[&](const J& x,int lo,int hi){need(x.is_number_integer());number(x,lo,hi);};
    auto list=[&](const J& a,unsigned n){need(a.is_array() && a.size()==n);};
    if(key=="view/modal" && modern){
        need(v.size()==(provider?17u:15u)+unsigned(v.contains("environment")));
        if(v.contains("environment")){
            auto& env=v.at("environment");need(provider && env.is_object() && env.size()==3);
            integer(env.at("trees"),0,4000);integer(env.at("cascades"),0,200);
            auto file=env.at("cloth").get<std::string>();
            need(file.starts_with("journey/") && file.size()<=128 && file.find("..")==file.npos &&
                 file.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_./-")==file.npos);
        }
        auto token=[&](const std::string& s){need(!s.empty() && s.size()<=64 &&
            s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==s.npos);};
        token(v.at("clip").get<std::string>());
        auto path=v.at("grid").get<std::string>();
        need(path.starts_with("journey/") && path.size()<=128 && path.find("..")==path.npos &&
             path.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_./-")==path.npos);
        list(v.at("size"),2);list(v.at("scale"),2);
        for(auto& n:v.at("size"))integer(n,8,4096);
        for(auto& n:v.at("scale"))number(n,.01,512);
        need(v.at("markers").is_object() && v.at("markers").size()<=128);
        for(auto& [id,p]:v.at("markers").items()){
            token(id);list(p,2);
            for(int i=0;i<2;i++)number(p.at(i),0,v.at("size").at(i).get<int>()-1);
        }
        list(v.at("seats"),3);
        for(auto& n:v.at("seats"))integer(n,0,4);
        integer(v.at("blades"),0,4);integer(v.at("wind"),0,100);integer(v.at("rate"),75,200);
        list(v.at("offsets"),4);
        for(unsigned i=0;i<4;i++){
            auto& row=v.at("offsets").at(i);list(row,i+1);
            for(auto& xyz:row)vector(xyz,-20,20);
        }
        auto model=[&](const J& item){list(item,2);for(auto& s:item)token(s.get<std::string>());};
        model(v.at("fallback"));
        need(v.at("equipment").is_object() && v.at("equipment").size()<=1024);
        for(auto& pair:v.at("equipment"))model(pair);
        list(v.at("styles"),4);
        for(auto& style:v.at("styles")){
            list(style,8);for(unsigned i=0;i<6;++i)number(style.at(i),-20,20);
            for(unsigned i=6;i<8;++i){list(style.at(i),2);for(auto& xyz:style.at(i))vector(xyz,-4,4);}
        }
        need(v.at("rigs").is_object() && v.at("rigs").size()<=128);
        for(auto& [id,r]:v.at("rigs").items()){
            token(id);need(r.is_array() && r.size()>=8 && r.size()<=10);
            integer(r.at(0),2,1024);
            auto bone=[&](const J& n){integer(n,1,r.at(0).get<int>()-1);};
            for(unsigned i=1;i<=3;++i)bone(r.at(i));
            for(unsigned i=4;i<=5;++i){
                list(r.at(i),2);for(auto& chain:r.at(i)){list(chain,3);for(auto& n:chain)bone(n);}
            }
            for(unsigned i=6;i<r.size();++i){
                need(r.at(i).is_array() && r.at(i).size()<=32);
                for(auto& n:r.at(i))if(i==8){list(n,2);for(auto& b:n)bone(b);}else bone(n);
            }
            list(r.at(7),2);
        }
    }else if(key=="view/modal"){
        need(v.size()==7);
        number(v.at("width"),1000,50000);
        number(v.at("altitude"),100,3000);
        number(v.at("distance"),90,1000);
        number(v.at("lift"),0,900);
        const auto& grid=v.at("terrain");
        need(grid.is_array() && grid.size()>=2 && grid.size()<=160);
        for(const auto& row:grid){
            need(row.is_array() && row.size()==grid.size());
            for(const auto& y:row)number(y,-2000,v.at("altitude").get<double>()-25);
        }
        const auto& mesh=v.at("carrier");
        need(mesh.is_array() && mesh.size()<=512);
        for(const auto& face:mesh){
            need(face.is_array() && face.size()==4);
            for(unsigned i=0;i<3;++i)vector(face[i],-1000,1000);
            vector(face[3],0,1);
        }
    }else{
        need(key=="view/observer" && v.size()==(provider?15:modern?13:8));
        if(modern){
            number(v.at("stable"),0,20);integer(v.at("sensitivity"),1,60);integer(v.at("pitch"),-89,86);
            need(v.at("direct").is_boolean() && v.at("collars").is_array() && v.at("collars").size()<=4);
            for(auto& slot:v.at("collars"))integer(slot,0,3);
        }
        number(v.at("fov"),35,120);
        vector(v.at("offset"),-100,100);
        need(v.at("capture").is_boolean());
        number(v.at("frame"),-1,65535);need(v.at("frame").is_number_integer());
        number(v.at("maskWeight"),0,1);
        const auto& hooks=v.at("hideHooks");
        need(hooks.is_array() && hooks.size()<=32);
        for(const auto& s:hooks)need(s.is_string() && !s.get_ref<const std::string&>().empty() && s.get_ref<const std::string&>().size()<=64);
        const auto& ids=v.at("hideAtomics");
        need(ids.is_array() && ids.size()<=128);
        for(const auto& id:ids){number(id,0,65535);need(id.is_number_integer());}
    }
    return v;
}
inline void ValidateView(std::string_view key,std::string_view text){(void)ReadView(key,text);}
}
