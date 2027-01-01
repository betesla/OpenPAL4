#pragma once
// Pure manifest contract shared by the manager, VM and player. A resource key
// identifies a patch document, not one wholesale module replacement.
#include <nlohmann/json.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::story {
using Json=nlohmann::json;
inline void Require(bool ok,const std::string& why) {
    if(!ok)throw std::invalid_argument(why);
}
inline void Fields(const Json& obj,std::initializer_list<std::string_view> fields) {
    Require(obj.is_object(),"expected object");
    for(const auto& [key,_]:obj.items())
        Require(std::find(fields.begin(),fields.end(),key)!=fields.end(),"unexpected field "+key);
}
inline int Integer(const Json& v) {
    Require(v.is_number_integer() && v.get<double>()>=INT32_MIN && v.get<double>()<=INT32_MAX,"expected i32");
    return v.get<int>();
}
inline std::string Name(const Json& v) {
    const auto& name=v.get_ref<const std::string&>();
    Require(!name.empty() && name.size()<=80 &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789")==name.npos,
            "invalid identifier");
    return name;
}
inline std::string Module(std::string name) {
    for(char& c:name)if(c>='a' && c<='z')c=char(c-'a'+'A');
    return name;
}
struct Signature { int id{}; std::string args; bool discard{}; };
inline Signature Describe(const std::string& name,bool allowDiscard=false) {
    // Do not invent service IDs, guess overloads or permit writable/out parameters.
    static constexpr struct Entry {int id;std::string_view declaration;} catalog[]={
#define PAL4_GAME_FUNCTION(number,text) {number,text},
#include "../scripting/game_function_catalog.inc"
#undef PAL4_GAME_FUNCTION
    };
    Signature result;
    for(const auto& row:catalog) {
        auto s=row.declaration;
        const auto open=s.find('('),space=s.find(' ');
        if(s.substr(space+1,open-space-1)!=name)continue;
        result.discard=allowDiscard && (s.starts_with("int ") || s.starts_with("bool "));
        Require(!result.id && (s.starts_with("void ") || result.discard),"ambiguous or non-void service "+name);
        result.id=row.id;
        auto args=s.substr(open+1,s.rfind(')')-open-1);
        while(!args.empty()) {
            const auto comma=args.find(',');
            auto type=args.substr(0,comma);
            while(type.starts_with(" "))type.remove_prefix(1);
            while(type.ends_with(" "))type.remove_suffix(1);
            if(type=="string &in")result.args+='s';
            else if(type=="int")result.args+='i';
            else if(type=="bool")result.args+='b';
            else if(type=="double")result.args+='d';
            else if(type=="float")result.args+='f';
            else throw std::invalid_argument("unsupported service type "+name);
            if(comma==args.npos)break;
            args.remove_prefix(comma+1);
        }
    }
    Require(result.id!=0,"unknown service "+name);
    return result;
}
inline std::uint64_t Bits(char type,const Json& value) {
    if(type=='i')return std::uint32_t(Integer(value));
    if(type=='b')return value.get<bool>()?1:0;
    Require(value.is_number() && std::isfinite(value.get<double>()),"invalid numeric argument");
    if(type=='d')return std::bit_cast<std::uint64_t>(value.get<double>());
    Require(type=='f' && std::isfinite(value.get<float>()),"invalid float argument");
    return std::bit_cast<std::uint32_t>(value.get<float>());
}
inline bool Equal(char type,const Json& a,const Json& b) {
    if(type!='s')return Bits(type,a)==Bits(type,b);
    for(const Json* v:{&a,&b}){
        const auto& s=v->get_ref<const std::string&>();
        Require(s.size()<=4096 && s.find('\0')==s.npos,"invalid text");
    }
    return a==b;
}
struct Edit {
    std::string origin,entry,name;
    Signature op;
    int occurrence{},count{};
    Json expected,args;
    std::map<std::size_t,std::string> writers;
};
class Patches {
    std::size_t count_{};
public:
    std::map<std::string,std::map<std::string,Edit>> modules;
    void add(const std::string& owner,const std::string& key,const Json& doc) {
        const auto origin=owner+":"+key;
        Fields(doc,{"format","edits"});
        const auto& edits=doc.at("edits");
        Require(Integer(doc.at("format"))==1 && edits.is_array() && !edits.empty() &&
                edits.size()<=128 && count_+edits.size()<=512,"invalid story patch format or budget");
        count_+=edits.size();
        for(const auto& item:edits) {
            Fields(item,{"module","entry","op","occurrence","count","expected","args"});
            auto module=Module(Name(item.at("module")));
            const auto entry=Name(item.at("entry")),name=Name(item.at("op"));
            auto sig=Describe(name);
            const auto occurrence=Integer(item.at("occurrence")),count=Integer(item.at("count"));
            const auto target=module+"/"+entry+"/"+name+"#"+std::to_string(occurrence);
            const auto& expected=item.at("expected");
            const auto& args=item.at("args");
            Require(count>occurrence && occurrence>=0 && count<=65536 && !sig.args.empty() &&
                    args.is_array() && expected.is_array() && args.size()==sig.args.size() &&
                    args.size()==expected.size(),"invalid selector/arity "+target);
            auto& map=modules[module];
            auto [it,created]=map.try_emplace(target,Edit{origin,entry,name,sig,occurrence,count,expected,expected,{}});
            auto& merged=it->second;
            bool changed=false;
            for(std::size_t i=0;i<args.size();++i) {
                const char kind=sig.args[i];
                Require(count==merged.count && Equal(kind,expected[i],merged.expected[i]),
                        "baseline conflict "+target+" "+origin+" vs "+merged.origin);
                if(Equal(kind,expected[i],args[i]))continue;
                changed=true;
                const auto writer=merged.writers.find(i);
                if(writer!=merged.writers.end()) {
                    Require(writer->second!=origin && Equal(kind,args[i],merged.args[i]),
                            "argument conflict "+target+"["+std::to_string(i)+"] "+origin+" vs "+writer->second);
                }else{
                    merged.writers.emplace(i,origin);
                    merged.args[i]=args[i];
                }
            }
            Require(changed,"empty edit "+target);
        }
    }
};
} // namespace pal4::story
