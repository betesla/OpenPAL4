#include "core/scene/machine_script_runtime.h"
#include <stdexcept>
#include <utility>

namespace pal4::portable {
struct MachineScriptRuntime::Impl final : IScriptTaskSpawnRuntime {
    MachineMoveServices& base;
    MachineScriptServices services;
    std::string function;
    std::uint32_t owner{};
    bool helper_pending{};

    Impl(MachineMoveServices& runtime, MachineScriptServices value)
        : base(runtime), services(std::move(value)) {
        const auto& spawn=services.spawn;
        if(!services.actor_control_active || !services.script_system_busy ||
           !services.script_path_active || !services.contains || !services.push ||
           !spawn.allocate || !spawn.allocate_helper || !spawn.free || !spawn.construct_helper ||
           !spawn.add_helper || !spawn.set_helper_owner || !spawn.notify_previous ||
           !spawn.mark_processed) throw std::invalid_argument("Machine Script services incomplete");
    }

    void BaseConstruct(std::uint32_t p) override { base.BaseConstruct(p); }
    std::uint32_t BaseDestruct(std::uint32_t p) override { base.BaseDestruct(p); return p; }
    std::uint8_t TransientInitialByte() override { return 0; }
    std::uint8_t ReadByte(std::uint32_t p) override { return base.ReadByte(p); }
    std::uint32_t ReadWord(std::uint32_t p) override { return base.ReadWord(p); }
    void WriteByte(std::uint32_t p,std::uint8_t v) override { base.WriteByte(p,v); }
    void WriteWord(std::uint32_t p,std::uint32_t v) override { base.WriteWord(p,v); }
    void FreeMemory(std::uint32_t p) override { services.spawn.free(p); }
    std::uint32_t CStringLength(std::uint32_t p) override { return base.CStringLength(p); }
    [[noreturn]] void ThrowLength() override { base.ThrowLength(); }
    std::uint32_t SetErrorFlag(std::uint32_t p,std::uint8_t v) override { return base.SetErrorFlag(p,v); }
    void ReallocateText(std::uint32_t p,std::uint32_t n) override { base.ReallocateText(p,n); }
    void CopyBytes(std::uint32_t d,std::uint32_t s,std::uint32_t n) override { base.CopyBytes(d,s,n); }
    std::string ReadCString(std::uint32_t p) override {
        std::string text(CStringLength(p),'\0');
        for(std::size_t i=0;i<text.size();++i) text[i]=static_cast<char>(ReadByte(p+static_cast<std::uint32_t>(i)));
        return text;
    }

    bool ActorControlActive() override { return services.actor_control_active(); }
    bool ScriptSystemBusy() override { return services.script_system_busy(); }
    // The scene script owner keeps the world module resident and performs
    // load, stack insertion and cleanup inside its Push callback.
    void InitializeScript() override {}
    bool ScriptCacheContains(std::string_view full) override {
        const auto prefix=ScriptTask::kScriptPath;
        if(full.size()<=prefix.size()+2 || !full.starts_with(prefix) ||
           full[prefix.size()]!='[' || full.back()!=']')
            throw std::logic_error("invalid Machine script cache key");
        return services.contains(full.substr(prefix.size()+1,full.size()-prefix.size()-2));
    }
    bool IsCsbMode() override { return true; }
    std::uint32_t ArenaContext() override { return owner; }
    std::uint32_t CreateInterpreter(bool csb,std::string_view path,std::string_view full,
                                    std::string_view name,std::uint32_t context) override {
        if(!csb || path!=ScriptTask::kScriptPath || !context || context!=owner ||
           full!=std::string(path)+"["+std::string(name)+"]" || !function.empty())
            throw std::logic_error("invalid Machine script interpreter");
        function=name;
        return owner;
    }
    void CheckInterpreter(std::uint32_t p) {
        if(p!=owner || function.empty()) throw std::logic_error("foreign Machine script interpreter");
    }
    bool AddScriptModule(std::uint32_t p) override { CheckInterpreter(p); return true; }
    void PushStackModule(std::uint32_t p) override {
        CheckInterpreter(p);
        if(!services.push(function)) ShowMissingScriptError();
    }
    void ReleaseInterpreter(std::uint32_t p) override { CheckInterpreter(p); function.clear(); }
    void ShowMissingScriptError() override { throw std::runtime_error("Machine script unavailable: "+function); }
    void CleanupScriptFiles() override {}
    std::uint32_t FindCachedScript(std::string_view path) override {
        if(path!=ScriptTask::kScriptPath) throw std::logic_error("foreign Machine script path");
        return services.script_path_active()?1u:0u;
    }

    std::uint32_t AllocateMemory(std::uint32_t n) override {
        if(!helper_pending) return services.spawn.allocate(n);
        helper_pending=false;
        if(n!=0x40u) throw std::logic_error("unexpected Machine Script helper size");
        return services.spawn.allocate_helper(n);
    }
    std::uint32_t ConstructHelperTask(std::uint32_t p) override { return services.spawn.construct_helper(p); }
    void AddHelperTask(std::uint32_t c,std::uint32_t p,std::uint32_t a,std::uint32_t b,std::uint32_t d) override {
        services.spawn.add_helper(c,p,a,b,d);
    }
    void SetHelperOwner(std::uint32_t p,std::uint32_t o) override { services.spawn.set_helper_owner(p,o); }
    void NotifyPreviousTask(std::uint32_t p) override { services.spawn.notify_previous(p); }
    void MarkProcessed(std::uint32_t c) override { services.spawn.mark_processed(c); }
};

MachineScriptRuntime::MachineScriptRuntime(MachineMoveServices& base,MachineScriptServices services)
    :impl_(std::make_unique<Impl>(base,std::move(services))) {}
MachineScriptRuntime::~MachineScriptRuntime()=default;
void MachineScriptRuntime::Construct(std::uint32_t task) { (void)ScriptTask::Construct(task,*impl_); }
void MachineScriptRuntime::Initialize(std::uint32_t task,std::uint32_t owner,std::uint32_t function,
                                      std::uint32_t wait,std::uint32_t context) {
    (void)ScriptTask::Initialize(task,owner,function,wait,context,*impl_);
}
void MachineScriptRuntime::Destruct(std::uint32_t task) { (void)ScriptTask::Destruct(task,*impl_); }
std::uint8_t MachineScriptRuntime::Enter(std::uint32_t task) {
    if(impl_->owner) throw std::logic_error("Machine script entry is reentrant");
    impl_->owner=impl_->ReadWord(task+0x54u);
    try {
        const auto result=ScriptTask::Enter(task,*impl_);
        impl_->owner=0;
        return result;
    } catch(...) {
        impl_->function.clear();
        impl_->owner=0;
        throw;
    }
}
std::uint8_t MachineScriptRuntime::Update(std::uint32_t task) { return ScriptTask::Update(task,*impl_); }
std::uint8_t MachineScriptRuntime::SpawnFollowup(std::uint32_t task) {
    impl_->helper_pending=impl_->ReadWord(task+0x58u)!=0 &&
        impl_->ReadWord(task+0x54u)!=0 && impl_->ReadWord(task+0x30u)==0;
    try {
        const auto result=ScriptTask::SpawnFollowup(task,*impl_);
        impl_->helper_pending=false;
        return result;
    } catch(...) {
        impl_->helper_pending=false;
        throw;
    }
}
}
