#include "core/scripting/layer_story.h"
#include "core/saves/layer_story_binding.h"
#include "core/saves/layer_bindings.h"
#include "core/base/gbk.h"
#include "core/resources/package.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace pal4::portable;
namespace {
void Check(bool ok,const char* detail){if(!ok)throw std::runtime_error(detail);}
template<class F> void Reject(F f){
    try{f();}catch(const std::logic_error&){return;}
    throw std::runtime_error("invalid input accepted");
}
const StoryBase anchor{"M01","1",10600,{1001},1001};
struct Host final:IScriptContextServices {
    std::vector<ScriptCall> calls;
    ScriptResponse Invoke(const ScriptRequest& req) override {
        calls.push_back(req.call);
        return {{},true};
    }
};
using Bytes=std::vector<std::byte>;
using Wait=StoryWait;
using Result=StoryResult;
struct Rig {
    ScriptGlobals globals{10600};
    Host host;
    ScriptStack stack{globals};
    std::shared_ptr<LayerStory> gate;
    explicit Rig(const StorySpec& spec,std::span<const std::byte> saved={}):
        gate(std::make_shared<LayerStory>(spec,anchor,7,saved)){
        stack.Compile("M01",R"(
            void init(){global_mvar=10600;}
            void func2003(){global_mvar+=1;giWait(0.25);global_mvar+=1;}
        )");
        Check(bool(stack.Push("M01","void init()",host)) && stack.Tick(0)==ScriptState::finished,"initialization");
        stack.SetEntryGate(gate); // as with an already-finished area initializer
        Check(stack.PopFinished(),"initialization retirement");
    }
    StoryRequest At(Wait wait){
        const auto req=gate->Pending();
        Check(req && req->wait==wait && req->generation==7 && req->sequence,"unexpected gate wait");
        Check(stack.State()==ScriptState::suspended && stack.Tick(20)==ScriptState::suspended &&
              globals[0]==10600,"original VM executed under the overlay");
        return *req;
    }
    void Advance(Wait wait,Result result){
        const auto req=At(wait);
        auto stale=req;
        ++stale.generation;
        Check(!gate->Complete(stale,result),"wrong generation accepted");
        Check(gate->Complete(req,result) && !gate->Complete(req,result),"missing or duplicate continuation");
    }
    void Push(){
        Check(bool(stack.Push("M01","void func2003()",host)) && stack.Depth()==1,"entry missing");
        Check(!stack.Push("M01","void func2003()",host),"active EVF reentered");
        Reject([&]{stack.SetEntryGate({});});
    }
    void Enter(){
        Push();
        Check(stack.WaitKind()==ScriptWaitKind::entry && !stack.Pending() && !gate->Save(),"loading must defer");
        Check(gate->View()==anchor && At(Wait::loadRoom).view.leader==1002,"uncommitted room leaked");
        Advance(Wait::loadRoom,Result::loaded);
        Check(gate->View().world=="demo.trial" && gate->View().room=="mirror" &&
              gate->View().party==std::vector<std::int32_t>{1002} && gate->Base()==anchor,"room/party ownership");
    }
    void Back(){
        Check(At(Wait::returnBase).view==anchor,"invalid destination");
        Advance(Wait::returnBase,Result::loaded);
        Check(gate->View()==anchor,"temporary party persisted");
    }
    void Resume(){
        Check(stack.Tick(0)==ScriptState::suspended && stack.WaitKind()==ScriptWaitKind::delay &&
              globals[0]==10601 && gate->Finished(),"prepared base continuation lost");
        Check(stack.Tick(.25)==ScriptState::finished && globals[0]==10602 && stack.PopFinished(),
              "base wait did not finish");
    }
};

void Exercise(const StorySpec& spec){
    Rig rig(spec);
    const auto ready=rig.gate->Save();
    Check(ready && !LayerStory(spec,anchor,8,*ready).NeedsResume(),"idle gate synthesized a continuation");
    rig.Enter();
    const auto old=rig.At(Wait::dialogue);
    Check(!rig.gate->Complete(old,Result::won) && !rig.gate->Committed(),"forged victory");
    Check(rig.gate->PresentDialogue(rig.stack) && !rig.gate->PresentDialogue(rig.stack),"dialogue issued twice");
    Check(rig.host.calls.size()==1 && rig.host.calls.front().system_id==240 &&
          std::get<std::string>(rig.host.calls.front().arguments.at(0))==spec.line,
          "wrong script dialogue payload");
    const auto token=rig.stack.Pending();
    Check(token && rig.stack.WaitKind()==ScriptWaitKind::external &&
          !rig.stack.Complete({token->context,token->sequence+1}) &&
          !rig.gate->Complete(old,Result::advance),"dialogue token ownership");
    const auto interrupted=rig.gate->Save();
    Check(interrupted.has_value(),"declarative dialogue cannot be saved");
    SaveLayers saved;
    saved.layers.push_back({spec.package,"story-key","10600",1,{"extension.map"},*interrupted});
    LayerRegistry providers{{spec.package,{"story-key",1,{},{}}}};
    const auto suspended=MountLayers(saved,"pal4.base",providers);
    Check(suspended.active.empty() && suspended.needs_branch &&
          suspended.suspended.at(spec.package)=="dependency" && rig.gate->Base()==anchor,"missing room consumed quest");
    providers["extension.map"]={"map-key",1,{},{}};
    const auto resumed=MountLayers(saved,"pal4.base",providers);
    const auto& node=resumed.active.at(spec.package).payload;
    auto historical=HistoricalStoryAnchor(spec,node);
    Check(historical==anchor && LayerStory(spec,historical,10,node).NeedsResume(),
          "reattached map did not recover the held continuation");
    auto wrong=spec;wrong.room="other";
    Reject([&]{(void)HistoricalStoryAnchor(wrong,node);});
    Check(rig.stack.Complete(*token) && !rig.stack.Complete(*token) &&
          rig.At(Wait::battle).monster==2501 && !rig.gate->Save(),"native dialogue completion");
    rig.Advance(Wait::battle,Result::lost);
    const auto lost=rig.gate->Save();
    Check(lost && !rig.gate->Committed(),"defeat committed a reward");
    Rig retry(spec,*lost);
    retry.Enter();
    retry.Advance(Wait::retry,Result::retry);
    retry.Advance(Wait::battle,Result::cancel);
    retry.Back();
    Check(retry.stack.Tick(0)==ScriptState::idle && retry.globals[0]==10600,"cancel advanced base");
    retry.Enter();
    retry.Advance(Wait::dialogue,Result::skip);
    retry.Back();
    retry.Resume();
    Check(!retry.gate->Committed(),"skip awarded an item");
    rig.Advance(Wait::retry,Result::retry);
    rig.Advance(Wait::battle,Result::won);
    const auto reward=rig.At(Wait::reward);
    Check(reward.eventKey=="demo.trial/mirror/win" && !rig.gate->Save(),"uncommitted reward persisted");
    rig.Advance(Wait::reward,Result::failed);
    Check(rig.At(Wait::reward).eventKey==reward.eventKey,"reward retry changed event key");
    rig.Advance(Wait::reward,Result::committed);
    const auto won=rig.gate->Save();
    Check(won && rig.gate->Committed(),"missing durable reward marker");
    rig.Advance(Wait::returnBase,Result::failed);
    Check(rig.gate->View()!=anchor,"failed return dropped overlay");
    rig.Back();
    rig.Resume();

    Rig recovery(spec,*won);
    Check(recovery.gate->NeedsResume() && recovery.gate->Committed(),"missing post-commit restore");
    recovery.Push();
    recovery.Back(); // never issues a second reward
    recovery.Resume();
    recovery.globals[0]=10600;
    recovery.Push();
    Check(recovery.stack.Tick(0)==ScriptState::idle && !recovery.gate->Pending() &&
          recovery.globals[0]==10600,"returned to original twice");

    Rig reload(spec,*interrupted);
    Check(reload.gate->NeedsResume(),"interrupted dialogue ignored");
    reload.Enter();
    Check(!reload.gate->Complete(old,Result::advance),"old receipt survived cold reconstruction");
    reload.Advance(Wait::dialogue,Result::advance);
    reload.Advance(Wait::battle,Result::lost);
    reload.Advance(Wait::retry,Result::skip);
    reload.Back();
    reload.Resume();

    auto broken=*won;
    broken.back()=std::byte{0};
    Reject([&]{LayerStory invalid(spec,anchor,7,broken);});
    auto changed=anchor;
    changed.story+=3;
    Reject([&]{LayerStory invalid(spec,changed,7,*interrupted);});
    Rig unavailable(spec);
    unavailable.Push();
    unavailable.Advance(Wait::loadRoom,Result::failed);
    Check(unavailable.stack.Tick(0)==ScriptState::idle && unavailable.gate->View()==anchor,"room failure stranded party");
    unavailable.Enter();
    Check(unavailable.gate->PresentDialogue(unavailable.stack),"dialogue did not start");
    Check(unavailable.stack.Complete(*unavailable.stack.Pending(),"cancelled"),"dialogue cancellation failed");
    unavailable.Back();
    Check(unavailable.stack.Tick(0)==ScriptState::idle,"dialogue cancellation executed base");

    Rig absent(spec);
    absent.stack.SetEntryGate({});
    Check(absent.stack.Push("M01","void func2003()",absent.host) &&
          absent.stack.Tick(0)==ScriptState::suspended && absent.globals[0]==10601 &&
          absent.stack.Tick(.25)==ScriptState::finished && absent.globals[0]==10602,
          "package removal blocked the original story");
}

void Original(const StorySpec& spec,const char* path){
    std::ifstream archive(path,std::ios::binary);
    Check(bool(archive),"cannot open script.cpk");
    PackageReader package(archive);
    ScriptGlobals globals{10600};Host host;ScriptStack stack(globals);
    const auto bytes=package.Read("M01.csb");
    stack.LoadCsb("M01",bytes,DecodeGbk);
    auto gate=std::make_shared<LayerStory>(spec,anchor,13);
    stack.SetEntryGate(gate);
    const auto frame=stack.Push(spec.world,spec.entry,host);
    Check(frame && stack.Tick(0)==ScriptState::suspended && host.calls.empty(),"real event not gated");
    auto advance=[&](Wait wait,Result result){
        const auto req=gate->Pending();
        Check(req && req->wait==wait && gate->Complete(*req,result),"CSB gate transition");
    };
    advance(Wait::loadRoom,Result::loaded);
    Check(gate->PresentDialogue(stack) && stack.Pending() && stack.Complete(*stack.Pending()),"CSB dialogue");
    advance(Wait::battle,Result::won);
    advance(Wait::reward,Result::committed);
    advance(Wait::returnBase,Result::loaded);
    Check(stack.TopId()==*frame && stack.Tick(0)==ScriptState::suspended && host.calls.size()==2 &&
          host.calls[0].system_id==240 && host.calls[1].system_id==80 && host.calls[1].story_before==10600 &&
          stack.Pending() && stack.Pending()->context==*frame && stack.Pending()->sequence==2,
          "real M01 script did not resume at its original first call");
    std::cout<<"M01.csb func2003: held, giTalk -> return -> original giMonsterStopPursuit, same context\n";
}
}

int main(int argc,char** argv){
    try{
        Check(argc==2 || argc==3,"usage: layer_story_tests entry.story [script.cpk]");
        std::ifstream file(argv[1],std::ios::binary);
        Check(bool(file),"missing author story");
        const std::string text((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        const auto spec=ReadStorySpec(text);
        Reject([&]{(void)ReadStorySpec(text+"\nstory=10500");});
        Reject([&]{(void)ReadStorySpec(text+"\nunsafe=1");});
        Exercise(spec);
        if(argc==3)Original(spec,argv[2]);
        std::cout<<"story: gate, dialogue, room, retry, skip, cancellation, invalid load, reward, re-entry and removal passed\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
