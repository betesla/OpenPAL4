#include "story_rules.h"
#include "story_rules_internal.h"
#include "story_rules_cfg.h"
#include "story_patch.h"
#include "story_action_roots.h"
#include "core/mods/story_nodes.h"
#include "p0_bridge.h"
#include "core/resources/package.h"
#include "core/scripting/csb.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

namespace pal4::mods {
namespace story_rules {
using namespace portable;
using Json=nlohmann::json;
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::invalid_argument(std::string("story map: ")+why);}
std::string Name(const Json& value){
    auto s=value.get<std::string>();
    Require(!s.empty() && s.size()<=80 &&
        s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789")==s.npos,
        "invalid identifier");
    return s;
}
int Integer(const Json& value){
    Require(value.is_number_integer() && value.get<double>()>=-2147483647.0 && value.get<double>()<=2147483647.0,
        "expected a signed integer");
    return value.get<int>();
}
struct Operation {int id;std::string_view name,signature;bool presentation;};
constexpr Operation operations[]={
    {74,"giPlayerLock","",false},{75,"giPlayerUnLock","",false},
    {291,"giFlashOutBlack","fbb",true},{292,"giFlashInBlack","fb",true},
    {250,"giPlayerCurrentSetPos","fff",false},{253,"giPlayerCurrentSetAng","f",false},
    {81,"giCameraSetMode","ib",true},{66,"giArenaReady","",false},
    {59,"giCameraCtrlDist","fb",true},{239,"giWait","d",true},
    {178,"giAddMoney","ib",false},
    {0,"requireStory","i",false},{0,"setStory","i",false},{0,"return","",false}
};
struct Call {const Operation* op;Json args;};

// Strict constant-call import. No executing a legacy script during installation,
// and no discarding branches, local loads, dynamic calls or unsupported opcodes.
std::vector<Call> Import(const CsbModule& module,const std::string& entry){
    const auto* function=module.Find(entry);
    Require(function && function->parameters.empty() && function->result.token==69,"missing void CSB entry");
    std::vector<Call> result;
    std::vector<std::uint32_t> constants;
    bool returned=false,cue=false;
    for(const auto& ins:function->instructions){
        Require(!returned,"trailing code after return");
        if(ins.opcode==108){
            Require(!cue && constants.empty(),"unsupported CSB cue sequence");
            cue=true;continue;
        }
        Require(cue,"missing CSB statement cue");
        if(ins.opcode==13 && !ins.operand && constants.empty()){returned=true;continue;}
        if(ins.opcode==2 && constants.size()<8){constants.push_back(std::uint32_t(ins.operand));continue;}
        Require(ins.opcode==97 && result.size()<256,"unsupported CSB node");
        const auto op=std::find_if(std::begin(operations),std::end(operations),[&](const auto& item){
            return item.id && std::uint32_t(-item.id)==ins.operand;
        });
        Require(op!=std::end(operations) && constants.size()==op->signature.size(),"unsupported CSB call");
        Json args=Json::array();
        for(const char type:op->signature){
            auto word=constants.back();constants.pop_back();
            if(type=='b')args.push_back((word&255u)!=0);
            else if(type=='i')args.push_back(std::bit_cast<std::int32_t>(word));
            else if(type=='f')args.push_back(std::bit_cast<float>(word));
            else throw std::invalid_argument("story map: unsupported CSB argument");
        }
        result.push_back({op,std::move(args)});cue=false;
    }
    Require(returned,"CSB entry did not return");
    return result;
}
std::string Emit(const Operation& op,const Json& args){
    Require(args.is_array() && args.size()==op.signature.size(),"invalid service arity");
    std::string params;
    for(std::size_t i=0;i<args.size();++i){
        const auto& value=args[i];
        if(i)params+=',';
        const auto type=op.signature[i];
        if(type=='i')params+=std::to_string(Integer(value));
        else if(type=='b')params+=(value.get<bool>()?"true":"false");
        else{
            Require(value.is_number(),"expected numeric argument");
            const double real=value.get<double>();
            Require(std::isfinite(real) && std::abs(real)<=1e7,"invalid numeric argument");
            if(op.id==239 || op.id==291 || op.id==292)Require(real>=0 && real<=120,"invalid wait");
            // AngelScript's decimal parsing and platform locale must not round
            // imported CSB float constants differently on another machine.
            const double exact=type=='f'?static_cast<double>(static_cast<float>(real)):real;
            auto number="pal4DoubleFromBits(0x"+[&]{
                std::string hex(16,'0');auto bits=std::bit_cast<std::uint64_t>(exact);
                for(int j=15;j>=0;--j){hex[j]="0123456789abcdef"[bits&15u];bits>>=4;}
                return hex;
            }()+")";
            params+=(type=='f'?"float("+number+")":number);
        }
    }
    if(op.name=="requireStory")return "if(global_mvar!="+params+")return;";
    if(op.name=="setStory")return "global_mvar="+params+";";
    if(op.name=="return")return "return;";
    if(op.id==178)Require(Integer(args[0])>0,"invalid grant");
    return std::string(op.name)+"("+params+");";
}
}
std::string Plan::Revision() const{
    return base.lock+":"+std::to_string(base.generation)+":"+base.digest+":"+(replacement?replacement->digest:"");
}
std::optional<Plan> Active(){
    auto source=GetContent("story/rules");
    if(!source)return {};
    Require(source->package=="pal4.base","only the official owner may set base progress");
    auto edit=GetContent("story/replacement");
    if(edit)Require(source->generation==edit->generation && source->lock==edit->lock &&
                    source->package!=edit->package,"mixed generation or owner");
    auto patches=SelectedContent("story/patch/");
    for(const auto& [key,patch]:patches)
        Require(patch.generation==source->generation && patch.lock==source->lock,"mixed patch generation");
    auto nodes=SelectedContent("story/nodes/");
    for(const auto& [key,node]:nodes)
        Require(node.generation==source->generation && node.lock==source->lock,"mixed node generation");
    return Plan{std::move(*source),std::move(edit),std::move(patches),std::move(nodes)};
}
std::vector<std::uint8_t> Read(const std::filesystem::path& archive,const std::string& module){
    std::ifstream file(archive,std::ios::binary);
    if(!file)throw std::runtime_error("story map: script.cpk unavailable");
    return PackageReader(file).Read(module+".csb");
}
namespace {
std::string Fold(std::string name){
    for(auto& c:name)if(c>='a' && c<='z')c=char(c-'a'+'A');
    return name;
}
struct Binding {
    std::string entry;
    const Operation* op;
    int occurrence;
    Json expected,args;
};
using Image=std::shared_ptr<const CsbModule>;
using Bindings=std::map<std::string,std::vector<Binding>>;
std::uint64_t Bits(char kind,const Json& item){
    if(kind=='d')return std::bit_cast<std::uint64_t>(item.get<double>());
    if(kind=='f')return std::bit_cast<std::uint32_t>(item.get<float>());
    if(kind=='b')return item.get<bool>()?1:0;
    return std::uint32_t(Integer(item));
}
// A service selector is not an absolute byte offset. Refuse dynamic arguments
// (including a jump into an argument list) rather than rewrite a shared push.
Image Adapt(const Image& source,const std::vector<Binding>& bindings){
    std::shared_ptr<CsbModule> changed;
    for(const auto& b:bindings){
        auto fn=source->Find(b.entry);
        Require(fn && std::count_if(source->functions.begin(),source->functions.end(),
            [&](const auto& f){return f.name==b.entry;})==1,"unknown/ambiguous binding entry");
        const auto& code=fn->instructions;
        int ordinal=b.occurrence;
        std::size_t pos=0;
        for(;pos<code.size();++pos)
            if(code[pos].opcode==97 && code[pos].operand==std::uint32_t(-b.op->id) && ordinal--==0)break;
        const auto n=b.op->signature.size();
        Require(pos<code.size() && pos>n && code[pos-n-1].opcode==108,"service selector not a literal statement");
        for(const auto& op:code)if(CsbDirectJump(op.opcode)){
            const auto target=std::int64_t(op.offset)+op.bytes+std::bit_cast<std::int32_t>(std::uint32_t(op.operand));
            Require(target<code[pos-n].offset || target>code[pos].offset,"jump into service statement");
        }
        for(std::size_t i=0;i<n;++i){
            const auto& ins=code[pos-1-i];
            const char kind=b.op->signature[i];
            Require(kind=='d'?ins.opcode==66:(ins.opcode==2 || ins.opcode==63),"service argument type drift");
            Require(ins.operand==Bits(kind,b.expected.at(i)),"service argument drift");
            const auto value=Bits(kind,b.args.at(i));
            if(value==ins.operand)continue;
            Require(ins.opcode!=63,"implicit zero has no writable operand");
            if(!changed)changed=std::make_shared<CsbModule>(*source);
            changed->functions.at(fn-source->functions.data()).instructions.at(pos-1-i).operand=value;
        }
    }
    if(changed)return changed;
    return source;
}
}
Compiled Compile(const Plan& plan,const std::filesystem::path& archive){
    const auto data=Json::parse(plan.base.text);
    const auto& roots=data.at("roots");
    Require(data.at("format")==1 && roots.is_array() && (!roots.empty() || data.contains("moduleImport")) &&
        roots.size()<=256,"invalid roots");
    std::map<std::string,Json> edits;
    if(plan.replacement){
        const auto patch=Json::parse(plan.replacement->text);
        const auto& list=patch.at("edits");
        Require(patch.at("format")==1 && list.is_array() && !list.empty() && list.size()<=256,"invalid edits");
        for(const auto& e:list){
            auto key=Name(e.at("module"))+"/"+Name(e.at("entry"))+"/"+Name(e.at("node"));
            Require(e.size()==4 && edits.emplace(key,e.at("args")).second,"duplicate or malformed edit");
        }
    }
    ScriptModuleImporter importer;
    std::map<std::string,Image> images;
    std::map<std::string,std::map<std::string,std::string>> structured;
    std::set<std::string> ids;
    Bindings catalog;
    if(data.contains("moduleImport")){
        const auto& policy=data.at("moduleImport");
        const auto& list=policy.at("bindings");
        Require(policy.at("format")=="csb-2.2" && policy.at("scope")=="*" &&
                list.is_array() && list.size()<=4096,"invalid module policy");
        std::set<std::string> targets;
        for(const auto& item:list){
            const auto module=Name(item.at("module")),entry=Name(item.at("entry"));
            const auto key=module+"/"+entry+"/"+Name(item.at("id"));
            const auto opName=Name(item.at("op"));
            const auto op=std::find_if(std::begin(operations),std::end(operations),
                [&](const auto& x){return x.name==opName && x.id && !x.signature.empty();});
            Require(op!=std::end(operations),"unknown binding operation");
            const auto ordinal=Integer(item.at("occurrence"));
            Require(ordinal>=0 && ids.insert(key).second &&
                targets.insert(Fold(module)+"/"+entry+"/"+opName+"/"+std::to_string(ordinal)).second,
                "duplicate or invalid service selector");
            const auto& expected=item.at("expected");
            auto args=item.value("args",expected);
            if(auto change=edits.find(key);change!=edits.end()){
                Require(op->presentation,"extension cannot modify base state");
                args=change->second;edits.erase(change);
            }
            Emit(*op,expected);Emit(*op,args);
            catalog[Fold(module)].push_back({entry,op,ordinal,expected,args});
        }
    }
    story::Nodes nodes;
    for(const auto& [key,source]:plan.nodes)
        nodes.add(source.package,key,Json::parse(source.text));
    if(!catalog.empty() || !plan.patches.empty() || !nodes.entries.empty()){
        story::Patches patches;
        for(const auto& [key,source]:plan.patches)
            patches.add(source.package,key,Json::parse(source.text));
        for(const auto& [module,_]:catalog)images.try_emplace(module);
        for(const auto& [module,_]:patches.modules)images.try_emplace(module);
        for(const auto& n:nodes.entries)images.try_emplace(n.module);
        for(const auto& root:roots){
            Require(root.value("import","")=="structured" ||
                    !nodes.targetsEntry(Name(root.at("module")),Name(root.at("entry"))),
                    "node targets an authored root");
            auto mod=patches.modules.find(Fold(Name(root.at("module"))));
            if(mod==patches.modules.end() || root.value("import","")=="structured")continue;
            // A separately authored AS body can mask its original CSB. Avoid
            // reporting successful changes to nodes that never execute.
            for(const auto& [_,edit]:mod->second)
                Require(edit.entry!=root.at("entry").get<std::string>(),"patch target has an authored root; use story/replacement");
        }
        importer=[catalog=std::move(catalog),patches=std::move(patches),nodes](std::string_view name,const Image& original)->Image{
            const auto it=catalog.find(Fold(std::string(name)));
            const auto candidate=it==catalog.end()?original:Adapt(original,it->second);
            return story::Mark(nodes,name,original,story::Apply(patches,name,original,candidate));
        };
        // Validate every targeted module before publishing, even if the player
        // has not travelled there yet. Repeat against the real cold load.
        for(auto& [module,image]:images)
            image=importer(module,std::make_shared<CsbModule>(ReadCsb(Read(archive,module))));
    }
    std::vector<ScriptRootRule> rules;
    for(const auto& root:roots){
        const auto module=Name(root.at("module")),entry=Name(root.at("entry"));
        std::vector<Call> imported;
        if(root.contains("import")){
            auto& image=images[Fold(module)];
            if(!image)image=std::make_shared<CsbModule>(ReadCsb(Read(archive,module)));
            if(root.at("import")=="structured"){
                Require(!root.contains("nodes"),"structured root cannot discard authored nodes");
                // Let the original VM own suspended locals for a bound cue,
                // including nested callers; do not shadow it with a lowered AS root.
                if(nodes.targetsEntry(module,entry))continue;
                auto body=cfg::Lower(*image,entry).Run();
                structured[Fold(module)][entry]=body;
                rules.push_back({module,"void "+entry+"()",std::move(body)});
                continue;
            }
            Require(root.at("import")=="csb","unknown source format");
            imported=Import(*image,entry);
        }
        const auto& nodes=root.at("nodes");
        Require(nodes.is_array() && !nodes.empty() && nodes.size()<=256,"invalid node count");
        std::set<std::string> names;
        std::string body;
        std::size_t cursor=0;
        for(const auto& node:nodes){
            const auto id=Name(node.at("id"));
            Require(names.insert(id).second && !ids.contains(module+"/"+entry+"/"+id),"duplicate node");
            const auto name=Name(node.at("op"));
            const auto op=std::find_if(std::begin(operations),std::end(operations),
                [&](const auto& item){return name==item.name;});
            Require(op!=std::end(operations),"unknown operation");
            Require((name=="return")==(&node==&nodes.back()),"expected a single final return");
            Json args=Json::array();
            if(node.contains("from")){
                Require(cursor<imported.size() && Integer(node.at("from"))==int(cursor) &&
                        imported[cursor].op==op,"CSB action order or signature changed");
                args=imported[cursor++].args;
            }
            if(node.contains("args"))args=node.at("args");
            auto change=edits.find(module+"/"+entry+"/"+id);
            if(change!=edits.end()){
                Require(op->presentation,"extension cannot modify base rewards, progress or player position");
                args=change->second;edits.erase(change);
            }
            body+="pal4RootCue(); "+Emit(*op,args)+"\n";
        }
        Require(cursor==imported.size(),"unmapped CSB actions");
        rules.push_back({module,"void "+entry+"()",std::move(body)});
    }
    Require(edits.empty(),"extension references an unknown node");
    if(!structured.empty()){
        // Reject an already loaded or later reloaded module with a different
        // control graph. Text itself remains in that module's local table.
        importer=[adapt=std::move(importer),graphs=std::move(structured)](
            std::string_view name,const Image& original)->Image{
            Image image=adapt?adapt(name,original):original;
            if(auto it=graphs.find(Fold(std::string(name)));it!=graphs.end())
                for(const auto& [entry,body]:it->second)
                    Require(cfg::Lower(*image,entry).Run()==body,"runtime CSB graph differs from installed root");
            return image;
        };
    }
    return {std::move(rules),std::move(importer)};
}
}

bool InstallStoryRules(portable::ScriptStack& stack,const std::filesystem::path& archive){
    if(stack.Depth() && (stack.Depth()!=1 || stack.State()!=portable::ScriptState::finished))return false;
    auto plan=story_rules::Active();
    if(!plan){
        if(!stack.RootRevision().empty())stack.SetRootRules({},{});
        return false;
    }
    if(stack.RootRevision()!=plan->Revision()){
        auto compiled=story_rules::Compile(*plan,archive);
        story::Actions actions;
        for(const auto& [key,source]:SelectedContent("story/actions/")){
            story::Require(source.generation==plan->base.generation && source.lock==plan->base.lock,
                           "mixed action generation");
            const auto& action=actions.add(source.package,key,story::Json::parse(source.text));
            for(const auto& step:action.steps)
                if(step.kind!=story::Operation::battle)
                    compiled.roots.push_back(action_roots::rule(action,step));
        }
        stack.SetRootRules(plan->Revision(),std::move(compiled.roots),std::move(compiled.importer));
    }
    return true;
}
}
