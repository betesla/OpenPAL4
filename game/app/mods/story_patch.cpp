#include "story_patch.h"
#include "core/base/gbk.h"
#include "core/mods/node_program.h"

namespace pal4::story {
namespace {
using namespace portable;
// Same boundary as the layer ledger: presentations, movement and combat
// requests may change, rewards and persistent player/world unlocks must use
// their owner's save layer. Match the native service, never a quest or map.
void checkOwnership(int service){
    switch(service){
    case 70:case 100:case 101: // authoritative leader and membership
    case 98:case 99:case 109:case 112:case 178:case 179:case 212:case 213: // inventory
    case 106:case 108:case 145:case 204:case 219: // stats, skills, affinity
    case 83:case 110:case 111:case 122:case 130:case 157:case 159:case 160: // unlocks
        throw std::invalid_argument("persistent service requires an owned save layer");
    default:return;
    }
}
// Return the exact operand indices for a standalone CALLSYS statement. Never
// edit byte positions or use a backward search across an expression boundary.
std::vector<std::size_t> locate(const CsbModule& module,const CsbFunction& f,const Edit& edit,
                                std::size_t* cue=nullptr) {
    const auto& code=f.instructions;
    std::size_t end=code.size();
    int hits=0;
    for(std::size_t i=0;i<code.size();++i){
        const auto& ins=code[i];
        Require(ins.opcode!=85,"indexed jump in target function");
        if(ins.opcode==97 && ins.operand==std::uint32_t(-edit.op.id) && hits++==edit.occurrence)end=i;
    }
    Require(hits==edit.count && end<code.size(),"service count changed");
    auto start=end;
    while(start && code[start-1].opcode!=108)--start;
    Require(start && start<end,"literal statement cue missing");
    if(cue)*cue=start-1;
    auto cursor=start;
    auto take=[&](std::uint8_t op){
        Require(cursor<code.size() && code[cursor].opcode==op,"dynamic or unsupported argument expression");
        return code[cursor++].operand;
    };
    auto need=[&](std::uint8_t op,std::uint64_t bits){
        Require(take(op)==bits,"literal statement shape changed");
    };
    const auto& types=edit.op.args;
    std::vector<std::size_t> indices(types.size());
    std::vector<std::uint64_t> strings;
    for(std::size_t i=types.size();i--;) {
        Require(cursor<end,"truncated literal statement");
        indices[i]=cursor;
        if(types[i]=='s'){
            Require(take(90)<module.strings.size(),"missing string constant");
            need(97,std::uint32_t(-19));
            const auto slot=take(112);
            Require(slot && code.front().opcode==1 && slot<=code.front().operand &&
                    std::find(strings.begin(),strings.end(),slot)==strings.end(),"invalid string temporary");
            strings.push_back(slot);
            need(7,slot);take(10);take(3);take(115);need(0,1);take(11);need(0,1);need(2,slot);
        }else if(types[i]=='d')take(66);
        else if(code[cursor].opcode==63)take(63);
        else take(2);
    }
    unsigned slots=0;
    for(auto type:types){
        if(type=='s')need(118,slots);
        slots+=type=='d'?2:1;
    }
    Require(cursor==end,"unexpected instructions before service");
    need(97,std::uint32_t(-edit.op.id));
    if(edit.op.discard)take(88);
    for(auto slot:strings){
        need(7,slot);
        const auto type=take(110);
        Require(type<module.used_types.size() && module.used_types[type]=="string","invalid temporary release");
    }
    if(edit.op.discard)need(0,1);
    if(cue)Require(cursor<code.size() && code[cursor].opcode==108,"trigger did not end at a statement");
    for(const auto& ins:code)if(CsbDirectJump(ins.opcode)){
        const auto target=std::int64_t(ins.offset)+ins.bytes+std::bit_cast<std::int32_t>(std::uint32_t(ins.operand));
        Require(target<code[start].offset || target>code[cursor-1].offset,"jump enters literal statement");
    }
    return indices;
}
}

Image Mark(const NodeProgram& nodes,std::string_view name,const Image& original,const Image& candidate){
    std::shared_ptr<portable::CsbModule> output;
    const auto module=Module(std::string(name));
    std::map<std::string,std::vector<std::pair<std::size_t,std::size_t>>> spans;
    std::size_t work=0;
    // Bind the sole continuation owner first, regardless of the package
    // enumeration order. Append nodes share its marker, never its jump.
    std::vector<std::size_t> sorted;
    for(bool append:{false,true})for(std::size_t i=0;i<nodes.entries.size();++i)
        if(nodes.entries[i].chain==append)sorted.push_back(i);
    for(const auto i:sorted){
        const auto& n=nodes.entries[i];
        if(n.module!=module)continue;
        if(!output)output=std::make_shared<portable::CsbModule>(*candidate);
        const auto* f=original->Find(n.entry);
        Require(f && f->object_type.empty() && std::count_if(original->functions.begin(),original->functions.end(),
            [&](const auto& fn){return fn.name==n.entry;})==1,"ambiguous or missing trigger function "+n.entry);
        work+=f->instructions.size()+original->functions.size();
        Require(work<=8u*1024u*1024u,"trigger scan budget exceeded");
        auto& code=output->functions.at(f-original->functions.data()).instructions;
        auto match=[&](const Edit& e){
            std::size_t cue=0;
            auto selected=e;
            if(e.occurrence<0){
                const auto& ins=f->instructions;
                selected.count=int(std::count_if(ins.begin(),ins.end(),[&](const auto& c){
                    return c.opcode==97 && c.operand==std::uint32_t(-e.op.id);
                }));
                std::vector<int> hits;
                for(int k=0;k<selected.count;++k){
                    work+=ins.size();
                    Require(work<=8u*1024u*1024u,"symbolic trigger scan budget exceeded");
                    selected.occurrence=k;
                    try{
                        const auto slots=locate(*original,*f,selected,&cue);
                        bool equal=true;
                        for(std::size_t j=0;j<slots.size();++j){
                            const auto bits=ins.at(slots[j]).operand;
                            const auto type=e.op.args[j];
                            equal&=type=='s'?portable::DecodeGbk(original->strings.at(bits))==e.expected.at(j).get<std::string>()
                                            :bits==Bits(type,e.expected.at(j));
                        }
                        if(equal)hits.push_back(k);
                    }catch(const std::invalid_argument&){/* Not a standalone literal. */}
                }
                Require(hits.size()==1,"unique literal "+n.owner+"/"+n.key+" "+n.entry+"/"+e.name+
                        " matches="+std::to_string(hits.size())+" calls="+std::to_string(selected.count));
                selected.occurrence=hits.front();
            }
            const auto indices=locate(*original,*f,selected,&cue);
            for(std::size_t j=0;j<indices.size();++j){
                const auto& ins=f->instructions.at(indices[j]);
                const auto type=e.op.args[j];
                Require(type=='s'?portable::DecodeGbk(original->strings.at(ins.operand))==e.expected.at(j).get<std::string>()
                               :ins.operand==Bits(type,e.expected.at(j)),"trigger baseline drift "+n.key);
                Require(code.at(indices[j]).operand==ins.operand,"trigger/patch conflict "+n.key);
            }
            return cue;
        };
        const auto start=match(n.anchor);
        if(code[start].operand){
            const auto index=code[start].operand&65535;
            Require(!(index&postMarker) && n.chain && SameAnchor(n,nodes.entries.at(index-1)),
                    "overlapping story triggers "+n.owner+"/"+n.key);
        }
        auto end=n.resume?match(*n.resume):start;
        if(n.skipAnchor){
            // locate() already proved a literal, jump-free standalone call.
            for(end=start+1;end<code.size() && code[end].opcode!=108;++end){}
            Require(end<code.size(),"missing statement boundary");
        }
        Require(!n.resume || end>start,"trigger cannot resume backwards");
        for(auto j=start;j<end;++j){
            const auto& ins=code[j];
            Require(!portable::CsbDirectJump(ins.opcode) && ins.opcode!=13 && ins.opcode!=12 &&
                    ins.opcode!=100 && (ins.opcode!=108 || !ins.operand),"unsafe continuation span");
            if(ins.opcode==97)checkOwnership(-std::bit_cast<std::int32_t>(std::uint32_t(ins.operand)));
        }
        if(!code[start].operand){
            for(const auto& [first,final]:spans[n.entry])
                Require(end<first || start>final,"overlapping story continuation spans");
            spans[n.entry].emplace_back(start,end);
            code[start].operand=(std::uint64_t(end)<<16)|(i+1);
        }
        if(n.phase==Node::Phase::after){
            // If the around owner elects to run the original, its after
            // appendages must wait until the actual CALLSYS returns.
            auto post=start+1;
            while(post<code.size() && code[post].opcode!=108)++post;
            const auto marker=(std::uint64_t(post)<<16)|postMarker|(code[start].operand&65535);
            Require(post<code.size() && (!code[post].operand || code[post].operand==marker),
                    "post-call cue already owned at "+n.key);
            code[post].operand=marker;
        }
    }
    if(output)return output;
    return candidate;
}

Image Apply(const Patches& patches,std::string_view name,const Image& original,const Image& candidate) {
    if(patches.modules.empty())return candidate;
    const auto found=patches.modules.find(Module(std::string(name)));
    if(found==patches.modules.end())return candidate;
    auto result=std::make_shared<portable::CsbModule>(*candidate);
    std::size_t work=0;
    for(const auto& [target,edit]:found->second)try{
        checkOwnership(edit.op.id);
        const auto* f=original->Find(edit.entry);
        Require(f && f->object_type.empty() && std::count_if(original->functions.begin(),original->functions.end(),
            [&](const auto& fn){return fn.name==edit.entry;})==1,"ambiguous or absent function");
        work+=f->instructions.size()+original->functions.size();
        Require(work<=16u*1024u*1024u,"script patch scan budget exceeded");
        const auto indices=locate(*original,*f,edit);
        auto& dest=result->functions.at(f-original->functions.data());
        Require(dest.name==f->name && dest.instructions.size()==f->instructions.size(),"incompatible script policy");
        for(std::size_t i=0;i<indices.size();++i){
            const auto& old=f->instructions.at(indices[i]);
            auto& cell=dest.instructions.at(indices[i]);
            const auto type=edit.op.args[i];
            const bool changed=edit.writers.contains(i);
            Require(old.opcode==cell.opcode,"script policy changed operand shape");
            if(type=='s'){
                Require(portable::DecodeGbk(original->strings.at(old.operand))==edit.expected.at(i).get<std::string>(),
                        "original text drift at argument "+std::to_string(i));
                if(!changed)continue;
                const auto bytes=portable::EncodeGbk(edit.args.at(i).get<std::string>());
                Require(portable::DecodeGbk(bytes)==edit.args.at(i).get<std::string>(),"text is not CP936 round-trippable");
                Require(cell.operand==old.operand && result->strings.size()<65536,"text conflict or pool full");
                // Do not change another use of this interned literal.
                cell.operand=result->strings.size();
                result->strings.push_back(bytes);
            }else{
                auto expected=Bits(type,edit.expected.at(i));
                auto value=Bits(type,edit.args.at(i));
                Require(old.operand==expected,"original value drift at argument "+std::to_string(i));
                if(!changed)continue;
                Require(old.opcode!=63,"implicit zero has no writable operand");
                Require(cell.operand==expected || cell.operand==value,"another policy rewrote this argument");
                cell.operand=value;
            }
        }
    }catch(const std::exception& e){
        throw std::invalid_argument("story patch "+target+" ["+edit.origin+"]: "+e.what());
    }
    return result;
}
} // namespace pal4::story
