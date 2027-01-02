#include "core/scripting/script_stack.h"
#include "core/mods/engine_hooks.h"
#include "core/scripting/script_immediate.h"
#include "core/base/diagnostic_snapshots.h"
#include <deque>
#include <bit>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
bool Equal(std::string_view a,std::string_view b) {
    const auto lower=[](unsigned char c){return c>='A' && c<='Z'?c+('a'-'A'):c;};
    return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[&](auto x,auto y){return lower(x)==lower(y);});
}
bool Active(ScriptState state) {return state==ScriptState::prepared || state==ScriptState::suspended;}
constexpr std::string_view rootPrefix="@pal4/roots/";
void PublicModule(std::string_view module){
    if(module.starts_with(rootPrefix))throw std::invalid_argument("reserved script module");
}
}
struct ScriptStack::Impl {
    struct Unbound:IScriptServices {
        ScriptResponse Invoke(const ScriptCall&) override {throw std::logic_error("stack compiler context cannot execute");}
    } unbound;
    ScriptGlobals& globals;
    ScriptSession compiler;
    std::shared_ptr<IScriptEntryGate> gate;
    std::string revision,roots;
    std::vector<ScriptRootRule> rules;
    struct Frame:IScriptServices {
        std::uint64_t id,sequence{};
        IScriptContextServices& services;
        std::string module,declaration,mapped;
        ScriptWaitKind wait{};
        std::optional<ScriptToken> pending;
        std::optional<ScriptToken> immediate_end_wait;
        bool gated{};
        double remaining{};
        std::unique_ptr<ScriptSession> session;
        ScriptImmediateState immediate;std::uint64_t step_yields{};
        std::deque<std::string> recent_calls;
        std::uint32_t ImmediateMode() const override{return immediate.Current();}
        Frame(std::uint64_t value,IScriptContextServices& host):id(value),services(host) {}
        ScriptResponse Invoke(const ScriptCall& call) override {
            if(wait!=ScriptWaitKind::none)throw std::logic_error("script invoked a service while waiting");
            if(sequence==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("script request sequence exhausted");
            const ScriptToken token{id,++sequence};
            recent_calls.push_back(EncodeScriptCall(call));if(recent_calls.size()>16)recent_calls.pop_front();
            services.OnCall({token,call});
            if(call.system_id==55 || call.system_id==56){
                if(!call.arguments.empty())throw std::runtime_error("invalid immediate mode arguments");
                if(call.system_id==55)immediate.Begin();else {
                    immediate.End();
                    if(immediate.Current()!=1 && immediate_end_wait){wait=ScriptWaitKind::external;pending=immediate_end_wait;immediate_end_wait.reset();return {{},true};}
                }
                return {};
            }
            if(call.system_id==239) {
                if(call.arguments.size()!=1)throw std::runtime_error("invalid giWait arguments");
                remaining=std::get<double>(call.arguments[0]);
                if(!std::isfinite(remaining))throw std::runtime_error("nonfinite script delay");
                remaining=mods::EngineMilli<mods::EnginePoint::WaitMs>(remaining);
                wait=ScriptWaitKind::delay;pending=token;return {{},true};
            }
            auto response=services.Invoke({token,call});
            if(response.suspend && call.system_id==273 && immediate.Current()==1){immediate_end_wait=token;return {response.value,false};}
            if(response.suspend){wait=ScriptWaitKind::external;pending=token;}
            return response;
        }
    };
    std::vector<std::unique_ptr<Frame>> frames;
    std::vector<std::unique_ptr<Frame>> retired_during_callback;
    std::uint64_t next_id{};
    bool executing{};
    std::string empty_error;
    explicit Impl(ScriptGlobals& data):globals(data),compiler(data,unbound) {}
    void Inactive() const {if(executing)throw std::logic_error("cannot mutate an executing script stack");}
    struct Guard {
        Impl& stack;
        explicit Guard(Impl& value):stack(value){stack.executing=true;}
        ~Guard(){stack.executing=false;stack.retired_during_callback.clear();}
    };
    void Detach(Frame& frame,bool handoff=false) noexcept {
        if(frame.gated){frame.gated=false;gate->Detached(handoff);}
    }
};
ScriptStack::ScriptStack(ScriptGlobals& globals):impl_(std::make_unique<Impl>(globals)) {}
ScriptStack::~ScriptStack(){for(auto& frame:impl_->frames)impl_->Detach(*frame);}
std::string_view ScriptStack::RootRevision() const noexcept{return impl_->revision;}
void ScriptStack::SetRootRules(std::string revision,std::vector<ScriptRootRule> rules){
    SetRootRules(std::move(revision),std::move(rules),{});
}
void ScriptStack::SetRootRules(std::string revision,std::vector<ScriptRootRule> rules,ScriptModuleImporter importer){
    auto& self=*impl_;self.Inactive();
    for(const auto& frame:self.frames)if(Active(frame->session->State()))
        throw std::logic_error("root rules require a cold script stack");
    if(importer && revision.empty())throw std::invalid_argument("missing CSB import revision");
    std::string candidate;
    if(!rules.empty()){
        if(revision.empty() || rules.size()>256)throw std::invalid_argument("invalid root rule collection");
        std::string program;
        for(std::size_t i=0;i<rules.size();++i){
            const auto& rule=rules[i];
            PublicModule(rule.module);
            if(rule.module.empty() || rule.declaration.empty() || rule.body.size()>65536)
                throw std::invalid_argument("invalid script root");
            for(std::size_t j=0;j<i;++j)
                if(Equal(rule.module,rules[j].module) && Equal(rule.declaration,rules[j].declaration))
                    throw std::invalid_argument("duplicate script root");
            program+="void entry"+std::to_string(i)+"(){\n"+rule.body+"\n}\n";
        }
        // Build on the inactive side. Failed compilation never destroys a
        // working mapping or replaces the source CSB needed by nested calls.
        candidate=self.roots=="@pal4/roots/a"?"@pal4/roots/b":"@pal4/roots/a";
        try{self.compiler.Compile(candidate,program);}
        catch(...){self.compiler.UnloadModule(candidate);throw;}
    }
    try{self.compiler.SetModuleImporter(std::move(importer));}
    catch(...){if(!candidate.empty())self.compiler.UnloadModule(candidate);throw;}
    if(!self.roots.empty())self.compiler.UnloadModule(self.roots);
    self.roots=std::move(candidate);self.revision=std::move(revision);self.rules=std::move(rules);
}
void ScriptStack::SetEntryGate(std::shared_ptr<IScriptEntryGate> gate) {
    auto& self=*impl_;self.Inactive();
    for(const auto& frame:self.frames)
        if(Active(frame->session->State()))throw std::logic_error("entry gate requires a cold script stack");
    self.gate=std::move(gate);
}
bool ScriptStack::PresentEntryDialogue(IScriptEntryGate& gate,std::string_view text,std::string_view voice) {
    auto& self=*impl_;self.Inactive();
    if(self.gate.get()!=&gate || self.frames.empty())return false;
    auto& frame=*self.frames.back();
    if(!frame.gated || gate.Action()!=ScriptEntryAction::hold || frame.wait!=ScriptWaitKind::none)return false;
    Impl::Guard guard(self);
    // Reuse the original service chain, including the game's token sequence,
    // audio owner and layout. DialogServices normally suspends on giTalk.
    if(!frame.Invoke({240,self.globals[0],{std::string(text),std::string(voice)}}).suspend &&
       !frame.Invoke({244,self.globals[0],{}}).suspend)gate.DialogueClosed(true);
    return true;
}
void ScriptStack::Compile(std::string_view module,std::string_view source) {
    PublicModule(module);
    impl_->Inactive();impl_->compiler.Compile(module,source);
}
void ScriptStack::LoadCsb(std::string_view module,std::span<const std::uint8_t> bytes,std::function<std::string(std::string_view)> decoder) {
    PublicModule(module);
    impl_->Inactive();impl_->compiler.LoadCsb(module,bytes,std::move(decoder));
}
void ScriptStack::LoadCsbInstance(std::string_view module,std::string_view origin,
                                  std::span<const std::uint8_t> bytes,std::function<std::string(std::string_view)> decoder) {
    PublicModule(module);
    PublicModule(origin);
    impl_->Inactive();impl_->compiler.LoadCsbInstance(module,origin,bytes,std::move(decoder));
}
std::optional<std::uint64_t> ScriptStack::Push(std::string_view module,std::string_view declaration,IScriptContextServices& services) {
    auto& self=*impl_;self.Inactive();
    PublicModule(module);
    for(const auto& frame:self.frames)
        if(Active(frame->session->State()) && Equal(module,frame->module) && Equal(declaration,frame->declaration))return {};
    if(!self.compiler.HasFunction(module,declaration))return {};
    if(!self.frames.empty() && !Active(self.frames.back()->session->State()))
        throw std::logic_error("completed or failed script top must be retired before push");
    if(self.next_id==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("script context ID exhausted");
    auto frame=std::make_unique<Impl::Frame>(++self.next_id,services);
    frame->module=module;frame->declaration=declaration;frame->session=self.compiler.Fork(*frame);
    if(self.frames.empty() && !self.compiler.UsesSource(module))for(std::size_t i=0;i<self.rules.size();++i){
        const auto& rule=self.rules[i];
        if(Equal(module,rule.module) && Equal(declaration,rule.declaration)){
            frame->mapped="void entry"+std::to_string(i)+"()";
            if(rule.body.find("pal4RootText(")!=std::string::npos)frame->session->BindRootText(module);
            break;
        }
    }
    if(frame->mapped.empty())frame->session->Start(module,declaration);
    else frame->session->Start(self.roots,frame->mapped);
    if(self.gate && self.frames.empty()){
        self.frames.reserve(1);
        Impl::Guard guard(self);
        frame->gated=self.gate->Enter(module,declaration,self.globals[0]);
    }
    const auto id=frame->id;self.frames.push_back(std::move(frame));return id;
}
std::optional<std::uint64_t> ScriptStack::PushPreempting(std::string_view module,std::string_view declaration,
    IScriptContextServices& services,const CancelExternalWait& cancel_external) {
    auto& self=*impl_;self.Inactive();
    PublicModule(module);
    if((self.gate || !self.rules.empty()) && self.frames.empty())return Push(module,declaration,services);
    if(!self.frames.empty() && self.frames.back()->gated)return {};
    for(const auto& frame:self.frames)
        if(Active(frame->session->State()) && Equal(module,frame->module) && Equal(declaration,frame->declaration))return {};
    if(!self.compiler.HasFunction(module,declaration))return {};
    if(!self.frames.empty() && !Active(self.frames.back()->session->State()))
        throw std::logic_error("completed or failed script top must be retired before push");
    if(self.next_id==std::numeric_limits<std::uint64_t>::max())throw std::overflow_error("script context ID exhausted");
    auto frame=std::make_unique<Impl::Frame>(self.next_id+1,services);
    frame->module=module;frame->declaration=declaration;frame->session=self.compiler.Fork(*frame);
    frame->session->Start(module,declaration);
    self.frames.reserve(self.frames.size()+1);
    if(!self.frames.empty()) {
        auto& previous=*self.frames.back();
        if(previous.wait==ScriptWaitKind::external) {
            if(!cancel_external || !previous.pending)throw std::logic_error("external wait cancellation is unavailable");
            struct Guard {bool& flag;explicit Guard(bool& value):flag(value){flag=true;}~Guard(){flag=false;}} guard(self.executing);
            if(!cancel_external(*previous.pending))throw std::runtime_error("external wait cancellation failed");
        }
        previous.wait=ScriptWaitKind::none;previous.pending.reset();previous.remaining=0;
    }
    const auto id=++self.next_id;self.frames.push_back(std::move(frame));return id;
}
ScriptState ScriptStack::Tick(double elapsed,std::uint32_t budget,ScriptRunMode mode) {
    auto& self=*impl_;self.Inactive();
    if(!std::isfinite(elapsed) || elapsed<0 || !budget)throw std::invalid_argument("invalid script frame time or budget");
    if(self.frames.empty())return ScriptState::idle;
    auto& frame=*self.frames.back();
    if(!Active(frame.session->State()))return frame.session->State();
    if(frame.wait==ScriptWaitKind::external)return ScriptState::suspended;
    if(frame.gated){
        const auto action=self.gate->Action();
        if(action==ScriptEntryAction::hold)return ScriptState::suspended;
        self.Detach(frame,action==ScriptEntryAction::resume);
        if(action==ScriptEntryAction::cancel){
            frame.session->Cancel();
            self.frames.pop_back();
            return State();
        }
    }
    if(frame.wait==ScriptWaitKind::delay) {
        // Same remaining-time rule as ScriptWaitHandler::Update (IDA 5dfad0).
        frame.remaining-=elapsed;
        if(frame.remaining>0)return ScriptState::suspended;
        frame.remaining=0;frame.wait=ScriptWaitKind::none;frame.pending.reset();
    }
    Impl::Guard guard(self);
    const auto state=frame.session->Execute(budget,mode);
    if(frame.session->PauseReason()==ScriptPause::step)++frame.step_yields;
    return state;
}
bool ScriptStack::Complete(ScriptToken token,std::string_view error) {
    auto& self=*impl_;self.Inactive();
    for(auto& frame:self.frames) {
        if(frame->id!=token.context || !Active(frame->session->State()))continue;
        // giNpcEndAction inside IMM is joined at giIMMEnd. It may finish
        // while another service (M19's camera 003) still owns the wait.
        if(frame->immediate_end_wait==token) {
            frame->immediate_end_wait.reset();
        } else if(frame->wait==ScriptWaitKind::external && frame->pending==token) {
            frame->wait=ScriptWaitKind::none;
            frame->pending.reset();
        } else {
            return false;
        }
        if(frame->gated){
            Impl::Guard guard(self);
            self.gate->DialogueClosed(error.empty());
        }else if(!error.empty())frame->session->Fail(std::string(error));
        return true;
    }
    return false;
}
bool ScriptStack::ContainsActive(std::string_view module,std::string_view declaration) const {
    for(const auto& frame:impl_->frames)if(Active(frame->session->State()) && Equal(module,frame->module) && Equal(declaration,frame->declaration))return true;
    return false;
}
bool ScriptStack::ContainsCall(std::string_view module,std::string_view declaration) const {
    for(const auto& frame:impl_->frames)
        if(Active(frame->session->State()) && Equal(module,frame->module) &&
           (frame->mapped.empty()?frame->session->ContainsCall(frame->module,declaration):
            Equal(declaration,frame->declaration)))return true;
    return false;
}
bool ScriptStack::HasActiveContext(std::uint64_t id) const {
    for(const auto& frame:impl_->frames)if(frame->id==id && Active(frame->session->State()))return true;
    return false;
}
bool ScriptStack::HasActiveModule(std::string_view module) const {
    for(const auto& frame:impl_->frames)if(Active(frame->session->State()) && Equal(module,frame->module))return true;
    return false;
}
bool ScriptStack::HasFunction(std::string_view module,std::string_view declaration) const {
    if(module.starts_with(rootPrefix))return false;
    return impl_->compiler.HasFunction(module,declaration);
}
void ScriptStack::UnloadModule(std::string_view module) {
    PublicModule(module);
    impl_->Inactive();
    if(HasActiveModule(module))throw std::logic_error("cannot unload a module with an active script context");
    impl_->compiler.UnloadModule(module);
}
bool ScriptStack::PopFinished() {
    auto& self=*impl_;self.Inactive();
    if(self.frames.empty())return false;
    if(self.frames.back()->session->State()!=ScriptState::finished)throw std::logic_error("cannot retire an unfinished script context");
    self.frames.pop_back();return true;
}
void ScriptStack::Clear() {
    auto& self=*impl_;self.Inactive();
    for(auto& frame:self.frames){self.Detach(*frame);frame->session->Cancel();}
    self.frames.clear();
}
void ScriptStack::ClearExceptCurrent(ScriptToken current, const CancelExternalWait& cancel_external) {
    auto& self=*impl_;
    if(!self.executing || self.frames.empty() || self.frames.back()->id!=current.context)
        throw std::logic_error("script cache requires the active script context");
    // Detach now, but release the SDK contexts only after the active VM unwinds.
    self.retired_during_callback.reserve(self.retired_during_callback.size()+self.frames.size()-1);
    while(self.frames.size()>1) {
        auto previous=std::prev(self.frames.end(),2);
        auto& frame=**previous;
        if(frame.wait==ScriptWaitKind::external &&
           (!frame.pending || !cancel_external || !cancel_external(*frame.pending)))
            throw std::runtime_error("script cache could not cancel an external wait");
        self.Detach(frame);
        self.retired_during_callback.push_back(std::move(*previous));
        self.frames.erase(previous);
    }
}
std::size_t ScriptStack::Depth() const {return impl_->frames.size();}
std::uint64_t ScriptStack::TopId() const {return impl_->frames.empty()?0:impl_->frames.back()->id;}
ScriptState ScriptStack::State() const {
    if(impl_->frames.empty())return ScriptState::idle;
    return impl_->frames.back()->gated?ScriptState::suspended:impl_->frames.back()->session->State();
}
ScriptWaitKind ScriptStack::WaitKind() const {
    if(impl_->frames.empty())return ScriptWaitKind::none;
    const auto& frame=*impl_->frames.back();
    return frame.gated && frame.wait==ScriptWaitKind::none?ScriptWaitKind::entry:frame.wait;
}
std::optional<ScriptToken> ScriptStack::Pending() const {return impl_->frames.empty()?std::nullopt:impl_->frames.back()->pending;}
const std::string& ScriptStack::Error() const {return impl_->frames.empty()?impl_->empty_error:impl_->frames.back()->session->Error();}
std::string ScriptStack::DebugReport() const {
    std::ostringstream out;out<<"{\"schema\":1,\"error\":"<<JsonText(Error())<<",\"contexts\":[";bool first=true;
    for(const auto& frame:impl_->frames){
        if(!first)out<<',';
        first=false;
        const auto wait=frame->gated && frame->wait==ScriptWaitKind::none?ScriptWaitKind::entry:frame->wait;
        out<<"{\"id\":"<<frame->id<<",\"module\":"<<JsonText(frame->module)<<",\"entry\":"<<JsonText(frame->declaration);
        if(frame->gated)out<<",\"entry_gate\":true";
        if(!frame->mapped.empty())out<<",\"root_revision\":"<<JsonText(impl_->revision)<<",\"mapped\":"<<JsonText(frame->mapped);
        out<<",\"state\":"<<static_cast<unsigned>(frame->gated?ScriptState::suspended:frame->session->State())<<",\"wait_kind\":"<<static_cast<unsigned>(wait)
            <<",\"wait_remaining\":"<<(std::isfinite(frame->remaining)?std::to_string(frame->remaining):"null")<<",\"wait_remaining_bits\":"<<std::bit_cast<std::uint64_t>(frame->remaining)<<",\"sequence\":"<<frame->sequence<<",\"frames\":[";
        bool first_location=true;for(const auto& location:frame->session->DebugFrames()){
            if(!first_location)out<<',';
            first_location=false;
            out<<"{\"function\":"<<JsonText(location.function)<<",\"function_id\":"<<location.function_id
                <<",\"instruction\":"<<location.instruction<<",\"bytecode_offset\":"<<location.bytecode_offset
                <<",\"opcode\":"<<location.opcode<<",\"source_line\":"<<location.source_line<<'}';
        }
        out<<"],\"recent_calls\":[";bool first_call=true;for(const auto& call:frame->recent_calls){if(!first_call)out<<',';first_call=false;out<<JsonText(call);}out<<"]}";
    }
    out<<"]}";return out.str();
}
std::uint32_t ScriptStack::ImmediateMode() const{return impl_->frames.empty()?0:impl_->frames.back()->immediate.Current();}
std::uint32_t ScriptStack::SavedImmediateMode() const{return impl_->frames.empty()?0:impl_->frames.back()->immediate.Saved();}
std::uint64_t ScriptStack::StepYields() const{return impl_->frames.empty()?0:impl_->frames.back()->step_yields;}
} // namespace pal4::portable
