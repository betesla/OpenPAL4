// Standalone PC/Android native contract. Takes verified local CSB files. The
// VM is genuine; this test acknowledges game services instead of rendering.
#include "app/mods/story_patch.h"
#include "core/mods/story_actions.h"
#include "core/mods/story_nodes.h"
#include "core/mods/story_cue.h"
#include "core/base/gbk.h"
#include "core/scripting/csb_execution.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace pal4::portable;
using namespace pal4::story;
namespace fs=std::filesystem;
Image load(const fs::path& path){
    std::ifstream file(path,std::ios::binary);
    Require(bool(file),"missing module "+path.string());
    std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(file)),{});
    return std::make_shared<const CsbModule>(ReadCsb(data));
}
Json doc(const fs::path& path){
    std::ifstream file(path);
    Require(bool(file),"missing document "+path.string());
    return Json::parse(file);
}
template<class F>void reject(F fn,std::string_view message){
    try{fn();}
    catch(const std::invalid_argument& e){
        Require(std::string_view(e.what()).find(message)!=message.npos,"wrong failure: "+std::string(e.what()));
        return;
    }
    throw std::runtime_error("expected rejection: "+std::string(message));
}
struct Recorder final : IScriptServices {
    std::vector<ScriptCall> calls;
    ScriptResponse Invoke(const ScriptCall& call)override{
        calls.push_back(call);
        if(call.system_id==287 || call.system_id==288)return {std::int32_t{0},true};
        return {{},true};
    }
};
auto play(const Image& image,int start=161100){
    ScriptGlobals globals{start};
    Recorder host;
    CsbExecution vm(image,"func2001",globals,host,DecodeGbk);
    for(unsigned n=0;n<300;++n){
        const auto state=vm.Execute();
        if(state==ScriptState::finished){
            Require(globals[0]==161200 && host.calls.size()==n,"unexpected M19 execution outcome");
            return host.calls;
        }
        Require(state==ScriptState::suspended && vm.PauseReason()==ScriptPause::service,
                "unexpected VM state "+vm.Error());
    }
    throw std::runtime_error("VM budget exceeded");
}
void intercept(const Image& m19) {
    auto policy=Json::parse(R"({"format":1,"module":"M19","entry":"func2001","mode":"chain",
        "anchor":{"op":"giAddCombatMonster","occurrence":0,"count":1,"expected":[2573,1]},
        "steps":[{"op":"wait","seconds":0.1},{"op":"resume"}]})");
    Nodes nodes;
    nodes.add("one","story/nodes/a",policy);
    nodes.add("two","story/nodes/b",policy);
    const auto image=Mark(nodes,"M19",m19,m19);
    {
        Nodes flexible;
        auto selector=policy;
        selector["anchor"]={{"match","unique"},{"op","giAddCombatMonster"},{"expected",{2573,1}}};
        flexible.add("third","story/nodes/symbolic",selector);
        flexible.add("fourth","story/nodes/another",selector);
        (void)Mark(flexible,"M19",m19,m19);
        auto mixed=selector;
        mixed["mode"]="around";mixed["skipAnchor"]=true;
        flexible.add("host","story/nodes/replace",mixed);
        reject([&]{flexible.add("other","story/nodes/duel",mixed);},"exclusive");
        mixed["mode"]="after";mixed.erase("skipAnchor");
        flexible.add("fifth","story/nodes/post",mixed);
        const auto hooks=Mark(flexible,"M19",m19,m19);
        const auto& code=hooks->Find("func2001")->instructions;
        const auto cue=std::find_if(code.begin(),code.end(),[](const auto& ins){
            return ins.opcode==108 && (ins.operand&65535u)==3u;});
        Require(cue!=code.end() && (code.at(cue->operand>>16).operand&65535u)==(postMarker|3u),
                "expected a primary and a post-call marker");
        Require(play(hooks).size()==play(m19).size(),"disabled mixed markers changed CSB");
        selector["anchor"]["expected"][0]=2000;
        reject([&]{Nodes drift;drift.add("third","a",selector);(void)Mark(drift,"M19",m19,m19);},"matches=0");
        selector["anchor"]["count"]=1;
        reject([&]{Nodes{}.add("one","bad",selector);},"ordinal");
    }
    policy["anchor"]["expected"][0]=2000;
    reject([&]{Nodes drift;drift.add("one","a",policy);(void)Mark(drift,"M19",m19,m19);},"baseline drift");
    struct WaitOnce: Cue {
        int count{};
        const void* instance{};
        bool wait(const void* execution,IScriptServices&,const ScriptGlobals&,const Local&,
                  std::uint64_t tag,std::size_t& resume) override {
            if(!count++){instance=execution;return true;}
            Require(instance==execution && count==2,"duplicated or redirected cue");
            resume=tag>>16;
            return false;
        }
        ~WaitOnce(){if(activeCue==this)activeCue=nullptr;}
    } cue;
    ScriptGlobals globals{161100};
    Recorder host;
    CsbExecution vm(image,"func2001",globals,host,DecodeGbk);
    const auto original=play(m19);
    activeCue=&cue;
    for(unsigned i=0;i<300;++i){
        auto state=vm.Execute();
        if(state==ScriptState::finished)break;
        Require(state==ScriptState::suspended && vm.PauseReason()==ScriptPause::service,"M19 suspend");
    }
    activeCue=nullptr;
    Require(cue.count==2 && globals[0]==161200 && host.calls.size()==original.size(),"M19 resume");
    for(std::size_t i=0;i<host.calls.size();++i)
        Require(host.calls[i].system_id==original[i].system_id && host.calls[i].arguments==original[i].arguments &&
                host.calls[i].story_before==original[i].story_before,"resume changed original service");
    std::cout<<"M19 node adapter: pause, resume, baseline drift, original calls unchanged\n";
}
void encounter(const Image& m19,const Json& classic){
    Patches p;
    p.add("author.one","story/patch/monster",classic);
    auto slot=classic;
    slot["edits"][0]["args"]={2573,2};
    p.add("author.two","story/patch/slot",slot);
    p.add("author.three","story/patch/same",classic);
    auto world=classic;
    auto& e=world["edits"][0];
    e["op"]="giStartCombat";e["expected"]={"M19A"};e["args"]={"M19B"};
    p.add("author.four","story/patch/world",world);
    auto changed=Apply(p,"m19",m19,m19);
    auto original=play(m19),active=play(changed);
    Require(original.size()==216 && active.size()==original.size() && play(changed,161200).empty(),
            "guard or service count mismatch");
    unsigned additions{},starts{},voices{};
    for(std::size_t i=0;i<original.size();++i){
        const auto& a=original.at(i);
        const auto& b=active.at(i);
        Require(a.story_before==b.story_before && a.system_id==b.system_id,"service order changed");
        if(a.system_id==92){
            Require(std::get<std::int32_t>(a.arguments.at(0))==2573 &&
                    std::get<std::int32_t>(a.arguments.at(1))==1 &&
                    std::get<std::int32_t>(b.arguments.at(0))==2726 &&
                    std::get<std::int32_t>(b.arguments.at(1))==2,"argument merge failed");
            ++additions;
        }else if(a.system_id==96){
            Require(std::get<std::string>(a.arguments.at(0))=="M19A" &&
                    std::get<std::string>(b.arguments.at(0))=="M19B","isolated string failed");
            ++starts;
        }else{
            Require(a.arguments==b.arguments,"unrelated change");
            if(a.system_id==240)++voices;
        }
    }
    Require(additions==1 && starts==1 && voices==36,"missing service");
    auto conflict=classic;
    conflict["edits"][0]["args"][0]=2001;
    reject([&]{auto copy=p;copy.add("conflict","test",conflict);},"argument conflict");
    conflict["edits"][0]["expected"][0]=2000;
    reject([&]{auto copy=p;copy.add("drift","test",conflict);},"baseline conflict");
    auto stale=[&]{
        Patches wrong;
        wrong.add("stale","test",conflict);
        (void)Apply(wrong,"M19",m19,m19);
    };
    reject(stale,"original value drift");
    conflict["edits"][0]["count"]=2;
    reject(stale,"service count changed");
    conflict["edits"][0]["op"]="unknown";
    reject(stale,"unknown service");
    auto& award=conflict["edits"][0];
    award["op"]="giAddMoney";award["expected"]={30,false};award["args"]={500,false};
    reject(stale,"persistent service");
    reject([&]{(void)Apply(p,"M19",changed,changed);},"original value drift");
    Require(Apply({},"M19",m19,m19)==m19,"unmount did not restore original");
    std::cout<<"M19 216 services, 36 dialogue, (2573,1)->(2726,2), M19A->M19B (mock handoff), guard, drift, conflicts OK\n";
}
void pacing(const Image& image,const Patches& p,const std::string& module,const std::string& entry,double old,double value){
    const auto patched=Apply(p,module,image,image);
    auto delay=[&](const Image& m){
        const auto& code=m->Find(entry)->instructions;
        for(std::size_t i=1;i<code.size();++i)if(code[i].opcode==97 && code[i].operand==std::uint32_t(-239))
            return std::bit_cast<double>(code[i-1].operand);
        throw std::runtime_error("missing giWait");
    };
    Require(delay(patched)==value && delay(Apply({},module,image,image))==old,"delay or unmount mismatch");
    std::cout<<module<<" delay "<<old<<" -> "<<value<<" -> "<<old<<"\n";
}
void steps(const Json& document){
    Actions actions;
    const auto& a=actions.add("test","test",document);
    Run run;
    auto start=[&]{Require(run.signal(actions,a.owner,a.start,1),"start");};
    Require(!run.signal(actions,a.owner,a.start,0) && !run.signal(actions,"stranger",a.start,1),"unauthorized action");
    start();
    auto stale=run.dispatch();
    Require(!run.signal(actions,a.owner,a.start,1) && run.signal(actions,a.owner,a.cancel,1),"reentry/cancel");
    Require(run.complete(stale,Result::done)==Result::cancelled,"timer cancellation");
    for(auto outcome:{Result::done,Result::lost,Result::escaped,Result::cancelled,Result::error}){
        start();
        for(auto kind:{Operation::wait,Operation::dialogue}){
            Require(run.step().kind==kind && !run.step().script().empty(),"bad script step");
            auto token=run.dispatch();
            reject([&]{(void)run.complete(stale,Result::done);},"stale");
            Require(!run.complete(token,Result::done),"sequence stopped early");
        }
        Require(run.step().kind==Operation::battle && run.step().party.at(0)==1002,"battle missing");
        auto token=run.dispatch();
        if(outcome==Result::cancelled)run.signal(actions,a.owner,a.cancel,1);
        auto result=run.complete(token,outcome==Result::cancelled?Result::done:outcome);
        if(outcome==Result::done){
            Require(!result && run.step().kind==Operation::dialogue,"missing victory dialogue");
            result=run.complete(run.dispatch(),Result::done);
        }
        Require(result==outcome && !run.current(),"wrong receipt");
    }
    auto invalid=document;
    invalid["steps"][2]["party"]={1001,1001};
    reject([&]{Actions{}.add("test","test",invalid);},"distinct");
    std::cout<<"actions veto/wait/reentry/stale/cancel/continue/battle outcomes OK\n";
}
}
int main(int argc,char** argv)try{
    Require(argc==5,"usage: story_patch_tests M19.csb M01.csb Q01.csb sample-directory");
    const fs::path folder=argv[4];
    encounter(load(argv[1]),doc(folder/"classic.xuliang/content/patch.json"));
    intercept(load(argv[1]));
    Patches p;
    p.add("pacing","patch",doc(folder/"demo.pacing/content/patch.json"));
    pacing(load(argv[2]),p,"M01","func2003",0.3,0.2);
    pacing(load(argv[3]),p,"Q01","func2002",1.,0.75);
    steps(doc(folder/"demo.duel.action/content/action.json"));
    std::cout<<"PASS (real CSB VM; recording game-service adapter)\n";
    return 0;
}catch(const std::exception& e){
    std::cerr<<"FAIL "<<e.what()<<'\n';return 1;
}
