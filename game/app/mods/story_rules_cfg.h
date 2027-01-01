#pragma once
// Lower supported statement graphs to editable, source-level AngelScript.
// The generic module image remains responsible for arbitrary CSB bytecode.
#include "core/scripting/csb.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace pal4::mods::story_rules::cfg {
using namespace portable;
inline void Check(bool ok,const char* reason){
    if(!ok)throw std::invalid_argument(std::string("CSB statement import: ")+reason);
}

struct Signature {std::string name,result;std::vector<std::string> args;};
inline Signature Describe(int id){
    std::string_view declaration;
    switch(id){
#define PAL4_GAME_FUNCTION(number,text) case number:declaration=text;break;
#include "core/scripting/game_function_catalog.inc"
#undef PAL4_GAME_FUNCTION
    default:throw std::invalid_argument("CSB statement import: unknown service "+std::to_string(id));
    }
    const auto space=declaration.find(' '),open=declaration.find('('),close=declaration.rfind(')');
    Signature out{std::string(declaration.substr(space+1,open-space-1)),std::string(declaration.substr(0,space)),{}};
    auto rest=declaration.substr(open+1,close-open-1);
    while(!rest.empty()){
        auto comma=rest.find(',');
        auto param=rest.substr(0,comma);
        const auto first=param.find_first_not_of(' ');
        if(first==param.npos)break;
        param.remove_prefix(first);
        Check(param.find("out")==param.npos,"writable argument");
        out.args.emplace_back(param.substr(0,param.find_first_of(" &")));
        if(comma==rest.npos)break;
        rest.remove_prefix(comma+1);
    }
    return out;
}
inline std::string Real(double value){
    Check(std::isfinite(value),"nonfinite constant");
    auto bits=std::bit_cast<std::uint64_t>(value);
    std::string hex(16,'0');
    for(int j=15;j>=0;--j){hex[j]="0123456789abcdef"[bits&15u];bits>>=4;}
    return "pal4DoubleFromBits(0x"+hex+")";
}
inline std::string Value(const CsbInstruction& i,std::string_view type){
    if(type=="string"){
        Check(i.opcode==90,"expected text");
        return "pal4RootText("+std::to_string(i.operand)+")";
    }
    if(type=="double"){
        Check(i.opcode==66,"expected double");
        return Real(std::bit_cast<double>(i.operand));
    }
    Check(i.opcode==2 || i.opcode==63,"expected scalar");
    const auto bits=static_cast<std::uint32_t>(i.operand);
    if(type=="int")return std::to_string(std::bit_cast<std::int32_t>(bits));
    if(type=="bool")return (bits&255u)?"true":"false";
    if(type=="float")return "float("+Real(std::bit_cast<float>(bits))+")";
    throw std::invalid_argument("CSB statement import: unsupported scalar");
}
inline const CsbFunction& Function(const CsbModule& module,const std::string& entry){
    const auto* f=module.Find(entry);
    Check(f && f->parameters.empty() && f->result.token==69 && f->object_type.empty(),"expected void function");
    Check(std::count_if(module.functions.begin(),module.functions.end(),
        [&](const auto& candidate){return entry==candidate.name;})==1,"ambiguous overload");
    return *f;
}

// Exact structural match, including ascending argument offsets, factory
// temporaries and release sequences. Never drop unknown code on a taken path.
class Lower {
    const CsbModule& module;
    const std::vector<CsbInstruction>& code;
    std::size_t pc{};
    std::uint64_t locals{};
    std::set<std::uint64_t> written;
    std::vector<std::uint32_t> ends;
    std::string declarations,body;
    bool At(unsigned op) const{return pc<code.size() && code[pc].opcode==op;}
    std::uint64_t Take(unsigned op){
        Check(At(op),"unexpected instruction");return code[pc++].operand;
    }
    void Need(unsigned op,std::uint64_t operand){Check(Take(op)==operand,"unexpected operand");}
    std::string Local(std::uint64_t n){
        Check(n && n<=locals,"invalid local");return "local"+std::to_string(n);
    }
    void Branch(){
        std::string variable;
        if(At(99)){Need(99,UINT32_MAX);variable="global_mvar";}
        else{
            const auto n=Take(4);Check(written.contains(n),"read before local assignment");
            variable=Local(n);
        }
        const auto value=std::bit_cast<std::int32_t>(std::uint32_t(Take(95)));
        const bool eq=At(16);
        const auto displacement=Take(eq?16:15);
        const auto& branch=code[pc-1];
        const auto dest=branch.offset+branch.bytes+displacement;
        Check(dest<=code.back().offset && (ends.empty() || dest<=ends.back()),"unstructured jump");
        ends.push_back(std::uint32_t(dest));
        body+="if("+variable+(eq?"==":"!=")+std::to_string(value)+"){\n";
    }
    void Service(){
        std::vector<CsbInstruction> args;
        std::vector<std::uint64_t> strings;
        while(At(63)||At(2)||At(66)||At(90)){
            const auto value=code[pc++];
            args.push_back(value);
            if(value.opcode!=90)continue;
            Check(value.operand<module.strings.size(),"invalid string index");
            Need(97,std::uint32_t(-19));const auto n=Take(112);
            Check(n && n<=locals,"string local outside frame");
            strings.push_back(n);
            Need(7,n);Take(10);Take(3);Take(115);Need(0,1);Take(11);Need(0,1);Need(2,n);
            // The legacy string constructor (-19) is also a step boundary.
            body+="pal4RootCue();\n";
        }
        if(At(100)){
            Check(args.size()==1 && strings.empty(),"invalid global assignment");
            Need(100,UINT32_MAX);
            body+="global_mvar="+Value(args.front(),"int")+";\n";
            return;
        }
        std::reverse(args.begin(),args.end());
        for(std::size_t i=0;i<args.size();++i)if(args[i].opcode==90)Need(118,i);
        const auto id=std::bit_cast<std::int32_t>(std::uint32_t(Take(97)));
        Check(id<0 && id>INT32_MIN,"invalid system function");
        const auto sig=Describe(-id);
        Check(args.size()==sig.args.size(),"service argument count");
        std::string call=sig.name+"(";
        for(std::size_t i=0;i<args.size();++i){
            if(i)call+=',';
            call+=Value(args[i],sig.args[i]);
        }
        call+=");";
        if(sig.result!="void")Take(88);
        for(auto n:strings){
            Need(7,n);
            const auto type=Take(110);
            Check(type<module.used_types.size() && module.used_types[type]=="string","non-string release");
        }
        if(sig.result!="void"){
            if(At(8)){
                Check(sig.result=="int","non-integer local");
                const auto n=Take(8);
                if(written.insert(n).second)declarations+="int "+Local(n)+"=0;\n";
                call=Local(n)+"="+call;
            }else Need(0,1);
        }
        body+=call+"\n";
    }
public:
    Lower(const CsbModule& source,const std::string& entry):module(source),code(Function(source,entry).instructions){}
    std::string Run(){
        if(At(1))locals=Take(1);
        while(pc<code.size()){
            while(!ends.empty() && code[pc].offset==ends.back()){ends.pop_back();body+="}\n";}
            Check(ends.empty() || code[pc].offset<ends.back(),"jump does not land on a statement");
            Take(108);body+="pal4RootCue(); ";
            if(At(13)){
                Need(13,0);
                Check(pc==code.size() && ends.empty(),"missing final return");
                return declarations+body+"return;";
            }
            if(At(99)||At(4))Branch();else Service();
        }
        throw std::invalid_argument("CSB statement import: missing return");
    }
};
}
