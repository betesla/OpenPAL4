#include "story_rules.h"
#include "story_rules_internal.h"
#include "core/base/gbk.h"
#include "core/scripting/layer_story.h"
#include <nlohmann/json.hpp>
#include <algorithm>

namespace pal4::mods {
namespace {
using namespace portable;
using Json=nlohmann::json;
void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(std::string("story replay: ")+reason);}

struct Recorder final:IScriptContextServices {
    std::vector<std::string> calls,waits;
    int reward{},camera{};
    void OnCall(const ScriptRequest& request) override {
        calls.push_back(EncodeScriptCall(request.call)); // includes giWait, intercepted by ScriptStack
    }
    ScriptResponse Invoke(const ScriptRequest& request) override {
        const auto id=request.call.system_id;
        if(id==178)reward+=std::get<std::int32_t>(request.call.arguments.at(0));
        if(id==81)camera=std::get<std::int32_t>(request.call.arguments.at(0));
        return {{},id==291 || id==292 || id==81};
    }
    void Finish(ScriptStack& stack,bool stepping=false){
        const auto mode=stepping?ScriptRunMode::original_steps:ScriptRunMode::until_wait;
        for(unsigned i=0;i<64;++i){
            const auto state=stack.Tick(0,10000,mode);
            if(state==ScriptState::finished){Require(stack.PopFinished() && !stack.Depth(),"failed root return");return;}
            if(state==ScriptState::failed)throw std::runtime_error(stack.Error());
            const auto token=stack.Pending();
            if(stepping && !token && state==ScriptState::suspended && stack.WaitKind()==ScriptWaitKind::none){
                waits.push_back("step:"+std::to_string(calls.size()));
                continue;
            }
            Require(token && token->context==stack.TopId(),"missing wait token");
            const auto count=calls.size();
            if(stack.WaitKind()==ScriptWaitKind::delay){
                waits.push_back("delay:"+std::to_string(token->sequence));
                const auto duration=Json::parse(stack.DebugReport()).at("contexts").at(0).at("wait_remaining").get<double>();
                Require(duration>0 && !stack.Complete(*token),"timer accepted external completion");
                Require(stack.Tick(duration*.5)==ScriptState::suspended && stack.Pending()==token && calls.size()==count,
                        "resumed before timer expired");
                const auto after=stack.Tick(duration*.5);
                Require(after==ScriptState::finished && stack.PopFinished() && !stack.Depth(),"missing timer return");
                return;
            }
            waits.push_back("external:"+std::to_string(token->sequence));
            auto wrong=*token;++wrong.sequence;
            Require(stack.WaitKind()==ScriptWaitKind::external && stack.Tick(10)==ScriptState::suspended &&
                    calls.size()==count && !stack.Complete(wrong) && stack.Complete(*token) && !stack.Complete(*token),
                    "duplicate, stale or premature wait completion");
        }
        throw std::runtime_error("story replay exceeded step budget");
    }
    Json Evidence(int story)const{
        return Json{{"calls",calls},{"waits",waits},{"camera",camera},{"reward",reward},{"story",story},{"returned",true}};
    }
};

enum class Route { original,base,selected };
Json Run(Route route,const std::filesystem::path& archive,const std::vector<std::uint8_t>& original,
         const story_rules::Compiled& rules){
    ScriptGlobals globals{10600};
    ScriptStack stack(globals);
    stack.LoadCsb("M01",original,DecodeGbk);
    // This second, authored control is intentionally independent of the
    // imported Steam event; it exercises branching, a timer and a base award.
    stack.Compile("pal4_trial",R"(
        void Reward(){
            if(global_mvar==10600){
                giCameraCtrlDist(350.0f,true);
                giWait(0.25);
                giAddMoney(30,false);
                global_mvar=10601;
            }
        }
    )");
    if(route==Route::base)stack.SetRootRules("baseline",rules.roots,rules.importer);
    if(route==Route::selected)Require(InstallStoryRules(stack,archive),"no active rule map");
    if(route!=Route::original){
        const std::string before(stack.RootRevision());
        bool rejected=false;
        try{stack.SetRootRules("broken",{{"M01","void EarthBall()","invalid syntax ;"}});}
        catch(const std::runtime_error&){rejected=true;}
        Require(rejected && stack.RootRevision()==before,"candidate failure destroyed original mapping");
    }
    const StoryBase anchor{"M01","1",10600,{1001},1001};
    StorySpec spec{"demo.test","arrival","M01","1","void EarthBall()",10600,
                   {"trial","mirror",10600,{1002},1002},1,"skip",""};
    auto gate=std::make_shared<LayerStory>(spec,anchor,1);
    stack.SetEntryGate(gate);
    Recorder arrival,trial,denied;
    Require(stack.PushPreempting("M01",spec.entry,arrival).has_value(),"original arrival missing");
    Require(stack.Tick(1)==ScriptState::suspended && stack.WaitKind()==ScriptWaitKind::entry &&
            stack.ContainsActive("M01",spec.entry) && arrival.calls.empty() && gate->Pending() &&
            !stack.Push("M01",spec.entry,arrival),"entry gate or identity lost");
    const auto debug=Json::parse(stack.DebugReport()).at("contexts").at(0);
    Require(debug.contains("mapped")== (route!=Route::original),"unexpected root dispatch");
    bool refused=false;
    try{stack.SetRootRules({},{});}catch(const std::logic_error&){refused=true;}
    Require(refused && gate->Complete(*gate->Pending(),StoryResult::skip),"stack replaced mid-gate");
    arrival.Finish(stack,true);
    Require(gate->Finished() && arrival.calls.size()==8 && arrival.waits.size()==17,"arrival actions incomplete");
    Json result{{"earthBall",arrival.Evidence(globals[0])}};
    Require(stack.Push("pal4_trial","void Reward()",trial).has_value(),"trial missing");
    trial.Finish(stack);
    Require(globals[0]==10601 && trial.reward==30 && trial.waits.size()==1,"lost base award");
    result["trial"]=trial.Evidence(globals[0]);
    Require(stack.Push("pal4_trial","void Reward()",denied).has_value(),"re-entry missing");
    denied.Finish(stack);
    Require(denied.calls.empty() && !denied.reward && globals[0]==10601,"repeat award");
    result["repeat"]=denied.Evidence(globals[0]);
    return result;
}

// The two VMs execute independently. Only the answers from the player and the
// asynchronous presentation backends are supplied here. Keep dialogue bytes
// in the in-memory comparison; never copy game text to the public report.
struct Segment final:IScriptContextServices {
    int answers{};
    std::vector<std::string> calls;
    std::vector<int> services;
    std::vector<double> delays;
    std::vector<std::pair<int,int>> items,equips;
    std::vector<std::array<std::int64_t,6>> checkpoints;
    int finalStory{};
    void OnCall(const ScriptRequest& r) override{
        calls.push_back(EncodeScriptCall(r.call));
        const auto id=r.call.system_id;
        services.push_back(id);
        const auto& args=r.call.arguments;
        if(id==239)delays.push_back(std::get<double>(args.at(0)));
        if(id==98 || id==109)(id==98?items:equips).emplace_back(
            std::get<std::int32_t>(args.at(0)),std::get<std::int32_t>(args.at(1)));
    }
    ScriptResponse Invoke(const ScriptRequest& r) override{
        switch(r.call.system_id){
        case 220:{
            const int index=std::get<std::int32_t>(r.call.arguments.at(0));
            Require(index>=0 && index<3,"invalid question");
            return {std::int32_t((answers>>index)&1),false};
        }
        case 287:case 133:return {std::int32_t(1),false};
        case 288:return {std::int32_t(1),true};
        case 291:case 292:case 293:case 65:case 81:case 240:return {{},true};
        default:return {};
        }
    }
    void Finish(ScriptStack& stack,const ScriptGlobals& globals){
        constexpr auto mode=ScriptRunMode::original_steps;
        double elapsed=0;
        for(unsigned i=0;i<2048;++i){
            const auto state=stack.Tick(elapsed,10000,mode);elapsed=0;
            if(state==ScriptState::failed)throw std::runtime_error(stack.Error());
            const auto token=stack.Pending();
            const auto kind=stack.WaitKind();
            checkpoints.push_back({std::int64_t(calls.size()),globals[0],std::int64_t(kind),
                token?std::int64_t(token->sequence):0,stack.ImmediateMode(),std::int64_t(stack.StepYields())});
            if(state==ScriptState::finished){
                finalStory=globals[0];
                Require(!token && stack.PopFinished() && !stack.Depth(),"missing segment return");
                return;
            }
            Require(state==ScriptState::suspended,"unexpected segment state");
            if(!token){Require(kind==ScriptWaitKind::none,"missing segment receipt");continue;}
            const auto count=calls.size();
            Require(token->context==stack.TopId() && token->sequence==count,"segment receipt drift");
            if(kind==ScriptWaitKind::delay){
                elapsed=delays.at(delays.size()-1)/2;
                Require(elapsed>0 && !stack.Complete(*token) &&
                    stack.Tick(elapsed,10000,mode)==ScriptState::suspended && stack.Pending()==token &&
                    count==calls.size(),"premature segment timer");
            }else{
                auto wrong=*token;++wrong.sequence;
                Require(kind==ScriptWaitKind::external && stack.Tick(12,10000,mode)==ScriptState::suspended &&
                    count==calls.size() && !stack.Complete(wrong) && stack.Complete(*token) && !stack.Complete(*token),
                    "external segment wait violated");
            }
        }
        throw std::runtime_error("segment exceeded step budget");
    }
    void Compare(const Segment& other) const{
        Require(calls==other.calls,"segment service arguments or story differ");
        Require(checkpoints==other.checkpoints && finalStory==other.finalStory,"segment steps or return differ");
    }
    Json Evidence()const{
        return Json{{"answers",answers},{"services",services},{"delays",delays},{"items",items},
            {"equip",equips},{"story",finalStory},{"checkpoints",checkpoints.size()},{"returned",true}};
    }
};
Segment Play(const std::string& module,const std::string& entry,const std::vector<std::uint8_t>& bytes,
             int story,int answers,const story_rules::Compiled* plan,bool as){
    Segment recording;recording.answers=answers;
    ScriptGlobals globals{story};
    ScriptStack stack(globals);
    if(as)stack.LoadCsb(module,bytes,DecodeGbk);
    if(plan)stack.SetRootRules("segment",as?plan->roots:std::vector<ScriptRootRule>{},plan->importer);
    if(!as)stack.LoadCsb(module,bytes,DecodeGbk);
    Require(stack.Push(module,"void "+entry+"()",recording).has_value(),"segment missing");
    const bool mapped=as && plan && std::any_of(plan->roots.begin(),plan->roots.end(),
        [&](const auto& root){return root.module==module && root.declaration=="void "+entry+"()";});
    Require(Json::parse(stack.DebugReport()).at("contexts").at(0).contains("mapped")==mapped,"wrong segment backend");
    recording.Finish(stack,globals);
    return recording;
}
Json Segments(const std::filesystem::path& archive,const story_rules::Plan& plan,
              const story_rules::Compiled& base,const story_rules::Compiled& active,bool& changed){
    Json report=Json::array();
    for(bool quiz:{true,false}){
        const std::string module=quiz?"Q01":"M01",entry=quiz?"func2002":"func2003";
        if(std::none_of(base.roots.begin(),base.roots.end(),[&](const ScriptRootRule& root){
            return root.module==module && root.declaration=="void "+entry+"()";
        }))continue; // pre-moduleImport packages
        const auto bytes=story_rules::Read(archive,module);
        Json branches=Json::array();
        for(int branch=-1;branch<(quiz?8:1);++branch){
            const int story=(quiz?10201:10600)+(branch<0?-1:0);
            const auto run=[&](const story_rules::Compiled* rules,bool as){
                return Play(module,entry,bytes,story,std::max(0,branch),rules,as);
            };
            const auto raw=run(nullptr,false);
            raw.Compare(run(&base,true));
            const auto selected=run(&active,false);
            selected.Compare(run(&active,true));
            Require(raw.checkpoints==selected.checkpoints && raw.finalStory==selected.finalStory &&
                raw.items==selected.items && raw.equips==selected.equips,"override changed base outcome");
            changed|=selected.calls!=raw.calls;
            if(branch<0)Require(raw.calls.empty() && raw.finalStory==story,"false branch executed");
            else {
                Require(raw.finalStory==(quiz?10300:10601) && raw.delays.size()==(quiz?6u:4u) &&
                    std::count(raw.services.begin(),raw.services.end(),288)==2 &&
                    std::count(raw.services.begin(),raw.services.end(),65)==1,"segment outcome missing");
                if(quiz){
                    std::vector<std::pair<int,int>> expected{{3103,1},{3241,1}},equip;
                    if(branch&1){expected.insert(expected.end(),{{3030,10},{3065,3},{3182,1}});equip.emplace_back(0,3666);}
                    if(branch&2){expected.insert(expected.end(),{{3006,10},{3062,5},{3182,1}});equip.emplace_back(0,3669);}
                    if(branch&4)expected.insert(expected.end(),{{3004,5},{3055,5},{3182,1}});
                    Require(raw.items==expected && raw.equips==equip,"missing conditional reward");
                }
            }
            branches.push_back({{"start",story},{"original",raw.Evidence()},{"activeDelays",selected.delays}});
        }
        const bool mapped=std::any_of(active.roots.begin(),active.roots.end(),
            [&](const auto& root){return root.module==module && root.declaration=="void "+entry+"()";});
        report.push_back({{"module",module},{"entry",entry},{"branches",branches},
            {"sourceEqualsAS",true},{"selectedCsbEqualsAS",mapped?Json(true):Json(nullptr)},
            {"selectedBackend",mapped?"AS":"CSB"}});
        if(quiz){
            // Deliberately local fixture, not a signed or mounted package.
            auto test=plan;
            auto data=Json::parse(test.base.text);
            auto& bindings=data.at("moduleImport").at("bindings");
            for(auto& binding:bindings)if(binding.at("module")==module && binding.at("id")=="openingWait"){
                test.replacement=TextContent{};
                test.replacement->text=R"({"format":1,"edits":[{"module":"Q01","entry":"func2002","node":"openingWait","args":[0.75]}]})";
                const auto edited=story_rules::Compile(test,archive);
                const auto direct=Play(module,entry,bytes,10201,7,&edited,false);
                direct.Compare(Play(module,entry,bytes,10201,7,&edited,true));
                const auto raw=Play(module,entry,bytes,10201,7,nullptr,false);
                Require(raw.delays.at(0)==1.0 && direct.delays.at(0)==0.75 &&
                    raw.checkpoints==direct.checkpoints && raw.items==direct.items && raw.finalStory==direct.finalStory,
                    "isolated service edit not applied");
                binding["expected"]={0.5};test.base.text=data.dump();
                bool rejected=false;
                try{(void)story_rules::Compile(test,archive);}catch(const std::invalid_argument&){rejected=true;}
                Require(rejected,"stale selector accepted");
                report.back()["isolatedEdit"]={{"delay",0.75},{"staleRejected",true}};
            }
        }
    }
    return report;
}
}
std::string ReplayStoryRules(const std::filesystem::path& archive){
    const auto plan=story_rules::Active();
    Require(plan.has_value(),"no signed story/rules");
    auto base=*plan;base.replacement.reset();base.patches.clear();base.nodes.clear();
    const auto rules=story_rules::Compile(base,archive);
    const auto original=story_rules::Read(archive,"M01");
    const auto legacy=Run(Route::original,archive,original,rules);
    const auto official=Run(Route::base,archive,original,rules);
    Require(legacy==official,"baseline differs from CSB or AngelScript");
    const auto actual=Run(Route::selected,archive,original,rules);
    bool changed=actual!=official;
    const auto activeRules=story_rules::Compile(*plan,archive);
    const auto segments=Segments(archive,base,rules,activeRules,changed);
    if(plan->patches.empty())
        Require(changed==plan->replacement.has_value(),"unexpected or missing replacement");
    Require(actual["repeat"]==official["repeat"] &&
        actual["earthBall"]["waits"]==official["earthBall"]["waits"],"replacement broke control flow");
    return Json{{"source","M01.csb/EarthBall"},{"control","pal4_trial/Reward (authored AngelScript fixture)"},
        {"revision",plan->Revision()},{"base",plan->base.package},
        {"patchDocuments",plan->patches.size()},
        {"nodeDocuments",plan->nodes.size()},
        {"replacement",plan->replacement?plan->replacement->package:""},{"changed",changed},
        {"baselineEqual",true},{"legacy",legacy},{"official",official},{"active",actual},{"segments",segments}}.dump();
}
}
