#include "core/scene/machine_task_owner.h"
#include "core/scene/machine_action_runtime.h"
#include "core/scene/machine_reward_runtime.h"
#include "core/scene/machine_start_rollback_runtime.h"
#include "core/scene/machine_move_runtime.h"
#include "core/scene/machine_active_object_runtime.h"
#include "core/effects/effect_playback.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scene/gob_machine.h"
#include "core/scene/gob_machine_inventory.h"
#include "core/scene/gob_machine_task_runtime.h"
#include "core/scene/gob_machine_trigger.h"
#include "core/resources/legacy_crc32.h"
#include "core/scripting/script_object_task_runtime.h"
#include "core/tasks/task_pointer_collection.h"
#include "core/tasks/time_wait_task.h"
#include "core/tasks/even_rotate_task.h"
#include "core/tasks/touch_other_task.h"
#include "core/resources/binary_xml_config.h"
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
void Require(bool value, const char* message) { if (!value) throw std::logic_error(message); }
template<std::size_t N> struct Image { GomTaskBaseState base; std::array<std::uint32_t, N> tail{}; };
static_assert(sizeof(Image<8>) == 0x5c && sizeof(Image<6>) == 0x54 && sizeof(Image<5>) == 0x50 && sizeof(Image<24>) == 0x9c);
constexpr bool IsTransformTask(std::int32_t kind){return kind==0 || kind==1 || kind==10 || kind==22 || kind==18;}
constexpr std::uint32_t TransformImageSize(std::int32_t kind){return kind==0?0x9cu:kind==1?0xa0u:kind==18?0x7cu:0xbcu;}
static_assert(sizeof(Image<25>)==0xa0 && sizeof(Image<32>)==0xbc);
struct TemporaryTaskText {
    ObjectMemory& memory;
    std::uint32_t address{};
    TemporaryTaskText(ObjectMemory& store,const std::string& text):memory(store){
        if(text.empty())return;
        if(text.size()>4095)throw std::length_error("Machine transform text too long");
        address=memory.Allocate(static_cast<std::uint32_t>(text.size()+1));
        for(std::size_t i=0;i<=text.size();++i)
            memory.WriteByte(address+static_cast<std::uint32_t>(i),static_cast<std::uint8_t>(text[i]));
    }
    ~TemporaryTaskText(){if(address)(void)memory.Free(address);}
};
}
struct MachineTaskOwner::Impl final : IGobMachineTaskRuntime {
    ObjectMemory& memory;
    TaskStateViews& views;
    ScriptObjectTaskRuntime& tasks;
    std::uint32_t owner;
    const BinaryXmlNode& config;
    MachineActionRuntime& action;
    MachineRewardRuntime& reward;
    IGobMachineInventoryRuntime& inventory_backend;
    MachineTriggerServices services;
    bool busy{}, failed{};
    std::int32_t reverseTransformKind{-1};
    std::unique_ptr<MachineStartRollbackRuntime> startRollback;
    std::unique_ptr<MachineMoveServices> moveServices;
    std::unique_ptr<MachineActiveObjectRuntime> activeServices;
    std::unique_ptr<MachineControlRuntime> controlServices;
    std::unique_ptr<MachineCameraRuntime> cameraServices;
    std::unique_ptr<MachineScriptRuntime> scriptServices;
    std::unique_ptr<MachineQuakeRuntime> quakeServices;
    std::vector<const BinaryXmlNode*> nodes;
    struct Record {
        std::int32_t type;
        std::shared_ptr<Image<8>> action;
        std::shared_ptr<Image<6>> reward;
        std::shared_ptr<GomTaskBaseState> transform;
        std::shared_ptr<Image<5>> wait;
        std::shared_ptr<Image<8>> touch;
        std::shared_ptr<Image<8>> active;
        std::shared_ptr<Image<2>> control;
        std::shared_ptr<Image<10>> camera;
        std::shared_ptr<Image<8>> script;
        std::shared_ptr<Image<5>> quake;
        std::string cameraName;bool cameraSeek{};
        std::shared_ptr<MachineMoveRuntime> moveLease;
        bool registered{},constructed{};
    };
    std::map<std::uint32_t, Record> records;
    struct Even final : IEvenRotateSpawnRuntime {
        Impl& h; explicit Even(Impl& v):h(v){}
        MachineMoveServices& m(){return *h.moveServices;}
        void BaseConstruct(std::uint32_t p)override{m().BaseConstruct(p);}
        std::uint32_t BaseDestruct(std::uint32_t p)override{m().BaseDestruct(p);return p;}
        std::uint8_t TransientInitialByte()override{return m().TransientInitialByte();}
        std::uint8_t ReadByte(std::uint32_t p)override{return m().ReadByte(p);}
        std::uint32_t ReadWord(std::uint32_t p)override{return m().ReadWord(p);}
        void WriteByte(std::uint32_t p,std::uint8_t v)override{m().WriteByte(p,v);}
        void WriteWord(std::uint32_t p,std::uint32_t v)override{m().WriteWord(p,v);}
        void FreeMemory(std::uint32_t p)override{m().FreeMemory(p);}
        void ConstructNameNode(std::uint32_t p)override{m().ConstructNameNode(p);}
        void ReleaseText(std::uint32_t p)override{m().ReleaseText(p);}
        bool AudioIsActive(std::uint32_t p)override{return m().AudioIsActive(p);}
        void AudioPlaySound(std::uint32_t p)override{m().AudioPlaySound(p);}
        bool EffectNeedsUpdate(std::uint32_t p)override{return m().EffectNeedsUpdate(p);}
        void EffectUpdate(std::uint32_t p)override{m().EffectUpdate(p);}
        void EffectReset(std::uint32_t p)override{m().EffectReset(p);}
        std::uint32_t CStringLength(std::uint32_t p)override{return m().CStringLength(p);}
        [[noreturn]] void ThrowLength()override{m().ThrowLength();}
        std::uint32_t SetErrorFlag(std::uint32_t p,std::uint8_t v)override{return m().SetErrorFlag(p,v);}
        void ReallocateText(std::uint32_t p,std::uint32_t n)override{m().ReallocateText(p,n);}
        void CopyBytes(std::uint32_t a,std::uint32_t b,std::uint32_t n)override{m().CopyBytes(a,b,n);}
        std::uint32_t BuildSoundPath(std::uint32_t p,std::string_view s)override{return m().BuildSoundPath(p,s);}
        std::uint32_t EmptyStringAddress()override{return m().EmptyStringAddress();}
        std::uint32_t AudioManager()override{return h.owner;}
        std::uint32_t PlayMusic(std::uint32_t manager,std::uint32_t p,std::uint32_t n)override{Require(manager==h.owner,"foreign Machine audio owner");return m().PlayMusic(p,n);}
        void ReleaseSoundPath(std::uint32_t p)override{m().ReleaseSoundPath(p);}
        std::uint32_t EffectManager()override{Require(h.services.effects!=nullptr,"Machine effect owner is not bound");return h.owner;}
        EvenRotateEffectHandle CreateEffect(std::uint32_t manager,std::uint32_t name,std::uint32_t position,std::uint32_t n,bool anchored)override{Require(manager==h.owner,"foreign Machine effect owner");const auto v=m().CreateEffect(name,position,n,anchored);return {v.first,v.second};}
        void ReleaseTemporaryEffect(EvenRotateEffectHandle v)override{m().ReleaseTemporaryEffect({v.first,v.second});}
        void SetEffectVisibility(std::uint32_t p,std::uint32_t f)override{m().SetEffectVisibility(p,f);}
        void RotateOwner(std::uint32_t o,const EvenRotateVector& v,std::uint32_t mode)override{Require(o==h.owner && mode==1u,"invalid Machine even rotation");Require(bool(h.services.compose_frame_rotation)&&bool(h.services.set_rotation),"Machine relative frame rotation is not bound");h.services.set_rotation(h.services.compose_frame_rotation({v.x,v.y,v.z}));}
        std::uint8_t AudioIsPlaying(std::uint32_t p)override{return m().AudioIsPlaying(p);}
        std::uint8_t AudioStopSound(std::uint32_t p)override{return m().AudioStopSound(p);}
        std::uint8_t AudioPauseSound(std::uint32_t p)override{return m().AudioPauseSound(p);}
        std::uint32_t AllocateMemory(std::uint32_t n)override{return m().AllocateMemory(n);}
        void AddReverseTask(std::uint32_t c,std::uint32_t p,std::uint32_t t)override{m().AddReverseTask(c,p,t);}
        void InitializeReverseTask(std::uint32_t p,std::uint32_t o,std::uint32_t speed,std::uint32_t sound,std::uint32_t st,std::uint32_t effect,std::uint32_t et,std::uint32_t c)override{(void)EvenRotateTask::Initialize(p,o,speed,sound,st,effect,et,c,*this);}
        void InsertOwnerTask(std::uint32_t c,std::uint32_t p)override{m().InsertOwnerTask(c,p);}
        void NotifyPreviousTask(std::uint32_t p)override{m().NotifyPreviousTask(p);}
        std::uint32_t ConstructHelperTask(std::uint32_t p)override{return m().ConstructHelperTask(p);}
        void AddHelperTask(std::uint32_t c,std::uint32_t p,std::uint32_t a,std::uint32_t b,std::uint32_t d)override{m().AddHelperTask(c,p,a,b,d);}
        void SetHelperOwner(std::uint32_t p,std::uint32_t o)override{m().SetHelperOwner(p,o);}
        void MarkProcessed(std::uint32_t c)override{m().MarkProcessed(c);}
    } even{*this};
    template<class F> void ExecuteTask(F operation) {
        Require(!busy && !failed, "Machine task callback is reentrant or failed");
        busy = true;
        struct Guard { bool& flag; ~Guard() { flag = false; } } guard{busy};
        try { operation(); } catch (...) { failed = true; throw; }
    }
    struct Life final : IScriptTaskLifecycle {
        Impl& host;
        explicit Life(Impl& h) : host(h) {}
        void Delete(std::uint32_t p, std::uint32_t flags) override {
            Require(flags == 1, "Machine task delete flags");
            host.Destruct(p);
        }
        void Begin(std::uint32_t p) override {
            host.ExecuteTask([&] {
                if (host.records.at(p).type == 0) {
                    auto& record=host.records.at(p);
                    if(!record.moveLease)record.moveLease=std::make_shared<MachineMoveRuntime>(*host.moveServices,p,host.owner);
                    record.moveLease->Begin();
                }
                else if (host.records.at(p).type == 1) (void)RotateTask::Enter(p,*host.moveServices);
                else if (host.records.at(p).type == 10) (void)MovementTask::Enter(p,*host.moveServices);
                else if (host.records.at(p).type == 22) (void)MoveSelfRotateTask::Enter(p,*host.moveServices);
                else if (host.records.at(p).type == 18) (void)EvenRotateTask::Enter(p,host.even);
                else if (host.records.at(p).type == 19) (void)TimeWaitTask::Enter(p,host.waitRuntime);
                else if (host.records.at(p).type == 17) (void)TouchOtherTask::Enter(p,host.touchRuntime);
                else if (host.records.at(p).type == 15) (void)ActiveObjectTask::Enter(p,*host.activeServices);
                else if (host.records.at(p).type == 13) (void)LockControlTask::Enter(p,*host.controlServices);
                else if (host.records.at(p).type == 14) (void)UnlockControlTask::Enter(p,*host.controlServices);
                else if (host.records.at(p).type == 11){auto& record=host.records.at(p);if(!host.cameraServices->Start(record.cameraName,record.cameraSeek))host.memory.WriteByte(p+0x3c,1);}
                else if (host.records.at(p).type == 12){host.cameraServices->Seek();host.memory.WriteByte(p+0x3c,1);}
                else if (host.records.at(p).type == 2) (void)host.scriptServices->Enter(p);
                else if (host.records.at(p).type == 20) (void)CameraQuakeTask::Enter(p,*host.quakeServices);
                else if (host.records.at(p).type == 21) (void)CameraQuakeTerminateTask::Enter(*host.quakeServices);
                else if (host.records.at(p).type == 3) (void)ActionTaskObject::Enter(p, host.action);
                else (void)GetItemTask::Enter(p, host.reward);
            });
        }
        void Tick(std::uint32_t p, float elapsed) override {
            host.ExecuteTask([&] {
                if (host.records.at(p).type == 0) host.records.at(p).moveLease->Tick(elapsed);
                else if (host.records.at(p).type == 1) (void)RotateTask::Update(p,elapsed,*host.moveServices);
                else if (host.records.at(p).type == 10) (void)MovementTask::Update(p,elapsed,*host.moveServices);
                else if (host.records.at(p).type == 22) (void)MoveSelfRotateTask::Update(p,elapsed,*host.moveServices);
                else if (host.records.at(p).type == 18) (void)EvenRotateTask::Update(p,elapsed,host.even);
                else if (host.records.at(p).type == 19) (void)TimeWaitTask::Update(p,elapsed,host.waitRuntime);
                else if (host.records.at(p).type == 17) (void)TouchOtherTask::Update(p,host.touchRuntime);
                else if (host.records.at(p).type == 15) (void)ActiveObjectTask::CheckStatus(p,0,*host.activeServices);
                else if (host.records.at(p).type == 13 || host.records.at(p).type == 14) {}
                else if (host.records.at(p).type == 11){if(host.cameraServices->Update())host.memory.WriteByte(p+0x3c,1);}
                else if (host.records.at(p).type == 12) {}
                else if (host.records.at(p).type == 2) (void)host.scriptServices->Update(p);
                else if (host.records.at(p).type == 20 || host.records.at(p).type == 21) {}
                else if (host.records.at(p).type == 3) (void)ActionTaskObject::Update(p, 0, host.action);
                else (void)GetItemTask::Update(p, host.reward);
            });
        }
        bool IsDurationComplete(std::uint32_t p) override {
            const auto type=host.records.at(p).type;
            if(type==18||type==20||type==21)return GomTaskBase::IsDurationComplete(host.views.TaskStateAt(p));
            if(type==10)return MovementTask::IsComplete(p,*host.moveServices)!=0;
            return host.memory.ReadByte(p+0x3c)!=0;
        }
        // Original vtable+C is ordinary Finish; reverse/followup is +10.
        void Finish(std::uint32_t) override {}
    };
    std::shared_ptr<Life> life;
    struct WaitRuntime final : ITimeWaitTaskSpawnRuntime {
        Impl& h; bool reverseImage{},helperImage{}; explicit WaitRuntime(Impl& v):h(v){}
        void BaseConstruct(std::uint32_t p) override {h.moveServices->BaseConstruct(p);}
        std::uint32_t BaseDestruct(std::uint32_t p) override {h.moveServices->BaseDestruct(p);return p;}
        std::uint32_t ReadWord(std::uint32_t p) override{return h.memory.ReadDword(p);}
        std::uint8_t ReadByte(std::uint32_t p) override{return h.memory.ReadByte(p);}
        void WriteWord(std::uint32_t p,std::uint32_t v) override{h.memory.WriteDword(p,v);}
        void WriteByte(std::uint32_t p,std::uint8_t v) override{h.memory.WriteByte(p,v);}
        std::uint32_t AllocateMemory(std::uint32_t n) override{if(reverseImage){Require(n==0x50,"unexpected reverse TimeWait image");reverseImage=false;return h.AllocateWaitStorage();}if(helperImage){Require(n==0x40,"unexpected TimeWait helper image");helperImage=false;return h.startRollback->SpawnRuntime().AllocateMemory(n);}return h.memory.Allocate(n);}
        void FreeMemory(std::uint32_t p) override{if(!p)return;if(h.records.contains(p))h.FreeWaitStorage(p);else if(h.startRollback->Owns(p))h.startRollback->SpawnRuntime().FreeMemory(p);else (void)h.memory.Free(p);}
        void AddReverseTask(std::uint32_t c,std::uint32_t p,std::uint32_t t) override{h.RegisterReverseWait(c,p,t);}
        void InsertOwnerTask(std::uint32_t c,std::uint32_t p) override{h.AppendTaskPointer(c,p);helperImage=true;}
        void NotifyPreviousTask(std::uint32_t p) override{helperImage=false;h.ReverseTask(p);}
        std::uint32_t ConstructHelperTask(std::uint32_t p) override{return h.startRollback->SpawnRuntime().ConstructHelperTask(p);}
        void AddHelperTask(std::uint32_t c,std::uint32_t p,std::uint32_t a,std::uint32_t b,std::uint32_t d) override{h.startRollback->SpawnRuntime().AddHelperTask(c,p,a,b,d);}
        void SetHelperOwner(std::uint32_t p,std::uint32_t o) override{h.startRollback->SpawnRuntime().SetHelperOwner(p,o);}
        void MarkProcessed(std::uint32_t c) override{h.startRollback->SpawnRuntime().MarkProcessed(c);}
    } waitRuntime{*this};
    struct TouchRuntime final : ITouchOtherTaskSpawnRuntime {
        Impl& h;std::uint32_t target{};bool helperImage{};explicit TouchRuntime(Impl& v):h(v){}
        void BaseConstruct(std::uint32_t p) override{h.moveServices->BaseConstruct(p);}
        std::uint32_t BaseDestruct(std::uint32_t p) override{h.moveServices->BaseDestruct(p);return p;}
        std::uint32_t ReadWord(std::uint32_t p) override{if(target && p==target+0x184)return h.services.touch_target_visible(target)?1u:0u;return h.memory.ReadDword(p);}
        std::uint8_t ReadByte(std::uint32_t p) override{return h.memory.ReadByte(p);}
        void WriteWord(std::uint32_t p,std::uint32_t v) override{h.memory.WriteDword(p,v);}
        void WriteByte(std::uint32_t p,std::uint8_t v) override{h.memory.WriteByte(p,v);}
        void InitializeEmptyString(std::uint32_t p) override{WriteWord(p,0);}
        void CleanupString(std::uint32_t p) override{const auto s=ReadWord(p);if(s)(void)h.memory.Free(s);WriteWord(p,0);}
        std::uint32_t CStringLength(std::uint32_t p) override{std::uint32_t n=0;while(h.memory.ReadByte(p+n)){if(++n>4096)throw std::length_error("TouchOther name too long");}return n;}
        std::uint32_t InitializeString(std::uint32_t p,std::uint32_t s,std::uint32_t n) override{CleanupString(p);const auto out=h.memory.Allocate(n+1);for(std::uint32_t i=0;i<=n;++i)h.memory.WriteByte(out+i,h.memory.ReadByte(s+i));WriteWord(p,out);return out;}
        std::uint32_t FindObjectByName(std::uint32_t s) override{std::string name;for(std::uint32_t i=0;const auto c=h.memory.ReadByte(s+i);++i){if(i>=4096)throw std::length_error("TouchOther name too long");name.push_back(static_cast<char>(c));}target=h.services.find_touch_target(name);return target;}
        void TouchObject(std::uint32_t p,std::uint32_t position) override{std::array<float,3> v{};for(unsigned i=0;i<3;++i)v[i]=std::bit_cast<float>(h.memory.ReadDword(position+i*4));h.services.touch_target(p,v);}
        bool ObjectDone(std::uint32_t p) override{return !p || h.services.touch_target_done(p);}
        std::uint32_t AllocateMemory(std::uint32_t n) override{if(helperImage){Require(n==0x40,"unexpected TouchOther helper image");helperImage=false;return h.startRollback->SpawnRuntime().AllocateMemory(n);}return h.memory.Allocate(n);}
        void FreeMemory(std::uint32_t p) override{if(!p)return;if(h.startRollback->Owns(p))h.startRollback->SpawnRuntime().FreeMemory(p);else (void)h.memory.Free(p);}
        std::uint32_t ConstructHelperTask(std::uint32_t p) override{return h.startRollback->SpawnRuntime().ConstructHelperTask(p);}
        void AddHelperTask(std::uint32_t c,std::uint32_t p,std::uint32_t a,std::uint32_t b,std::uint32_t d) override{h.startRollback->SpawnRuntime().AddHelperTask(c,p,a,b,d);}
        void SetHelperOwner(std::uint32_t p,std::uint32_t o) override{h.startRollback->SpawnRuntime().SetHelperOwner(p,o);}
        void NotifyPreviousTask(std::uint32_t p) override{h.ReverseTask(p);}
        void MarkProcessed(std::uint32_t c) override{h.startRollback->SpawnRuntime().MarkProcessed(c);}
    } touchRuntime{*this};

    Impl(ObjectMemory& m, TaskStateViews& v, ScriptObjectTaskRuntime& t,
         std::uint32_t o, const BinaryXmlNode& c, MachineActionRuntime& a,
         MachineRewardRuntime& r, IGobMachineInventoryRuntime& i, MachineTriggerServices s)
        : memory(m), views(v), tasks(t), owner(o), config(c), action(a), reward(r),
          inventory_backend(i), services(std::move(s)), life(std::make_shared<Life>(*this)) {
        Require(config.name == "PAL4_GameObject-machine" || config.name == "PAL4_GameObject-obstacle" || config.name == "PAL4_GAMEOBJECT_float", "Machine owner requires original machine, obstacle or LocalFloat config section");
        Require(owner && !services.arena.empty() && !services.scene.empty() &&
                bool(services.game_event), "incomplete Machine trigger services");
        for (auto offset : {0x258u, 0x268u}) {
            auto& state = tasks.ContainerStateAt(owner + offset);
            Require(memory.IsBorrowedRepresentation(owner + offset, std::as_bytes(std::span(&state, 1))) &&
                    state.sentinel && !state.count && state.ready &&
                    memory.ReadDword(state.sentinel) == state.sentinel &&
                    memory.ReadDword(state.sentinel + 4) == state.sentinel,
                    "Machine task owner requires actual empty constructed containers");
        }
        Index(config);
    }
    void Index(const BinaryXmlNode& n) { nodes.push_back(&n); for (const auto& child : n.children) Index(child); }
    const BinaryXmlNode& Node(std::uint32_t id) const {
        Require(id && id <= nodes.size(), "foreign Machine XML identity"); return *nodes[id - 1];
    }
    std::uint32_t Identity(const BinaryXmlNode& n) const {
        for (std::size_t k = 0; k < nodes.size(); ++k) if (nodes[k] == &n) return static_cast<std::uint32_t>(k + 1);
        throw std::logic_error("unindexed Machine XML node");
    }
    void Object(std::uint32_t p) const { Require(p == owner, "foreign Machine owner"); }
    void Container(std::uint32_t p) const { Require(p == owner + 0x258 || p == owner + 0x268, "foreign Machine container"); }
    void EnsureStartRollback() {
        if(startRollback)return;
        Require(bool(services.set_position) && bool(services.set_rotation), "Machine transform services are unavailable");
        startRollback=std::make_unique<MachineStartRollbackRuntime>(memory,views,tasks,owner,MachineStartRollbackServices{
            [this](const MoveTaskVector& v){services.set_position({v.x,v.y,v.z});
                for(unsigned i=0;i<3;++i)WriteFloat(owner+0xac+i*4,i==0?v.x:i==1?v.y:v.z);},
            [this](const MoveTaskVector& v){services.set_rotation({v.x,v.y,v.z});
                for(unsigned i=0;i<3;++i)WriteFloat(owner+0xa0+i*4,i==0?v.x:i==1?v.y:v.z);},
            [this](std::uint32_t task){ReverseTask(task);},
            [this](std::uint32_t object){Object(object);(void)GobMachine::BuildAndStartTaskRun(owner,*this);}
        });
    }
    void ReverseTask(std::uint32_t task) {
        if(startRollback && startRollback->Owns(task)){startRollback->Reverse(task);return;}
        if(records.contains(task) && (records.at(task).type==20 || records.at(task).type==21)){
            const auto type=records.at(task).type;const auto context=ReadWord(task+(type==20?0x4cu:0x40u));const auto originalOwner=ReadWord(task+(type==20?0x48u:0x3cu));
            if(!context||!originalOwner)return;
            const auto copy=CreateTask(type);tasks.AddTask(context,copy,"",{ReadWord(task+0xc),std::bit_cast<float>(ReadWord(task+0x10)),std::bit_cast<float>(ReadWord(task+0x14))});
            if(type==20)(void)CameraQuakeTask::Initialize(copy,owner,ReadWord(task+0x3c),ReadWord(task+0x40),ReadWord(task+0x44),0,*quakeServices);
            else (void)GomTaskOwnerContext::InitializePlain(copy,owner,0,*quakeServices);
            AppendTaskPointer(owner+0x2a0u,copy);
            if(const auto previous=ReadWord(task+0x30u)){ReverseTask(previous);return;}
            auto& spawn=startRollback->SpawnRuntime();const auto helper=ActionTaskFactory::CreateHelper(spawn);if(helper)spawn.AddHelperTask(context,helper,1u,0u,0u);spawn.SetHelperOwner(helper,owner);AppendTaskPointer(owner+0x2a0u,helper);spawn.MarkProcessed(context);return;
        }
        if(records.contains(task) && (records.at(task).type==11 || records.at(task).type==12)){
            const auto context=ReadWord(task+(records.at(task).type==11?0x60u:0x44u));
            if(!context || !ReadWord(task+0x40u))return;
            if(const auto previous=ReadWord(task+0x30u)){ReverseTask(previous);return;}
            auto& spawn=startRollback->SpawnRuntime();const auto helper=ActionTaskFactory::CreateHelper(spawn);
            if(helper)spawn.AddHelperTask(context,helper,1u,0u,0u);
            spawn.SetHelperOwner(helper,owner);AppendTaskPointer(owner+0x2a0u,helper);spawn.MarkProcessed(context);return;
        }
        if(records.contains(task) && records.at(task).type==17){touchRuntime.helperImage=ReadWord(task+0x30)==0;try{(void)TouchOtherTask::SpawnFollowup(task,touchRuntime);}catch(...){touchRuntime.helperImage=false;throw;}touchRuntime.helperImage=false;return;}
        if(records.contains(task) && records.at(task).type==15){(void)activeServices->SpawnFollowup(task);return;}
        if(records.contains(task) && records.at(task).type==2){(void)scriptServices->SpawnFollowup(task);return;}
        if(records.contains(task) && records.at(task).type==19){waitRuntime.reverseImage=true;try{(void)TimeWaitTask::SpawnFollowup(task,waitRuntime);}catch(...){waitRuntime.reverseImage=false;waitRuntime.helperImage=false;throw;}waitRuntime.reverseImage=false;waitRuntime.helperImage=false;return;}
        Require(records.contains(task) && IsTransformTask(records.at(task).type) && moveServices,"unsupported Machine reverse task");
        const auto kind=records.at(task).type;
        const auto previous=reverseTransformKind;reverseTransformKind=kind;
        struct Restore {std::int32_t& kind;std::int32_t previous;~Restore(){kind=previous;}} restore{reverseTransformKind,previous};
        if(kind==1)(void)RotateTask::SpawnReverseAndFollowup(task,*moveServices);
        else if(kind==10)(void)MovementTask::SpawnFollowup(task,*moveServices);
        else if(kind==22)(void)MoveSelfRotateTask::SpawnReverseAndFollowup(task,*moveServices);
        else if(kind==18)(void)EvenRotateTask::SpawnReverseAndFollowup(task,even);
        else (void)MoveTask::SpawnReverseAndFollowup(task,static_cast<IRotateTaskSpawnRuntime&>(*moveServices));
    }
    std::uint32_t AllocateWaitStorage(){
        Record record{};record.type=19;record.wait=std::make_shared<Image<5>>();
        const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.wait.get(),1)));
        try{views.BindTask(p,record.wait->base);records.emplace(p,std::move(record));}
        catch(...){memory.UnmapBorrowed(p);throw;}return p;
    }
    void FreeWaitStorage(std::uint32_t p){
        Require(records.contains(p) && records.at(p).type==19 && !records.at(p).registered,"invalid unregistered TimeWait storage");
        views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);
    }
    void RegisterReverseWait(std::uint32_t c,std::uint32_t p,std::uint32_t timing){
        Require(c==owner+0x268 && records.contains(p) && records.at(p).type==19 && !records.at(p).registered,"foreign Machine reverse TimeWait");
        records.at(p).constructed=true;tasks.RegisterTask(p,life);records.at(p).registered=true;
        tasks.AddTask(c,p,"",{ReadWord(timing),std::bit_cast<float>(ReadWord(timing+4)),std::bit_cast<float>(ReadWord(timing+8))});
    }
    std::uint32_t AllocateTransformStorage(std::int32_t kind) {
        Require(IsTransformTask(kind),"invalid Machine transform storage kind");
        Record record{};record.type=kind;
        auto image=std::make_shared<Image<32>>();
        record.transform=std::shared_ptr<GomTaskBaseState>(image,&image->base);
        const auto bytes=std::as_writable_bytes(std::span(image.get(),1));
        const auto p=memory.MapBorrowedBytes(bytes.first(TransformImageSize(kind)));
        bool bound=false;
        try{views.BindTask(p,*record.transform);bound=true;records.emplace(p,std::move(record));}
        catch(...){if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);throw;}
        return p;
    }
    void FreeTransformStorage(std::uint32_t p) {
        Require(records.contains(p) && IsTransformTask(records.at(p).type) && !records.at(p).registered,"invalid unregistered Machine transform storage");
        views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);
    }
    void DestructTransform(std::uint32_t p,std::int32_t kind){
        if(kind==1)RotateTask::Destruct(p,*moveServices);
        else if(kind==10)MovementTask::Destruct(p,*moveServices);
        else if(kind==22)MoveSelfRotateTask::Destruct(p,*moveServices);
        else if(kind==18)(void)EvenRotateTask::Destruct(p,even);
        else MoveTask::Destruct(p,*moveServices);
    }
    void EnsureMoveServices() {
        if(moveServices)return;
        EnsureStartRollback();
        moveServices=std::make_unique<MachineMoveServices>(memory,views,tasks,owner,
            [this](std::uint32_t object,const MoveTaskVector& v){Object(object);services.set_position({v.x,v.y,v.z});});
        moveServices->BindRotation([this](std::uint32_t object,const MoveTaskVector& v){
            Object(object);services.set_rotation({v.x,v.y,v.z});
        });
        moveServices->BindSelfRotation(services.frame_forward,services.compose_frame_rotation,services.effect_parent_to_frame);
        if(services.move_audio.play)moveServices->BindAudio(services.move_audio);
        if(services.effects){Require(bool(services.effect_position),"Machine effect position unavailable");auto* effects=services.effects;
            moveServices->BindClumpFrame([this](std::uint32_t clump){Require(clump==memory.ReadDword(owner+0x14) && clump>=0x10000u && clump<0x20000u,"foreign Machine clump");return 0x20000000u+clump;});
            moveServices->BindEffects({
                [effects](std::string_view name,std::array<float,3> v,std::int32_t repeats,bool clip){const auto h=effects->CreateAt(name,{v[0],v[1],v[2]},repeats,clip);return MoveTaskEffectHandle{h.id,h.system};},
                [effects](MoveTaskEffectHandle h){return effects->Contains({h.first,h.second});},
                [effects](MoveTaskEffectHandle& h){EffectPlayback::Handle value{h.first,h.second};effects->Stop(value);h={value.id,value.system};},
                [this,effects](MoveTaskEffectHandle h,std::uint32_t frame){Require(frame==0x20000000u+memory.ReadDword(owner+0x14),"foreign Machine effect frame");auto position=services.effect_position;effects->SetPositionFollower({h.first,h.second},[position]{const auto v=position();return Point3{v[0],v[1],v[2]};});}
            });}
        moveServices->BindSpawn({
            [this](std::uint32_t n){
                if(reverseTransformKind!=-1){
                    const auto kind=std::exchange(reverseTransformKind,-1);
                    Require(n==TransformImageSize(kind),"unexpected reverse Machine transform image size");
                    return AllocateTransformStorage(kind);
                }
                return memory.Allocate(n);},
            [this](std::uint32_t n){return startRollback->SpawnRuntime().AllocateMemory(n);},
            [this](std::uint32_t p){if(!p)return;if(records.contains(p)){FreeTransformStorage(p);return;}
                if(startRollback->Owns(p)){startRollback->SpawnRuntime().FreeMemory(p);return;}(void)memory.Free(p);},
            [this](std::uint32_t context,std::uint32_t p,std::uint32_t timing){
                Require(context==owner+0x268 && records.contains(p) && IsTransformTask(records.at(p).type) && !records.at(p).registered,
                    "foreign Machine reverse transform");
                records.at(p).constructed=true;tasks.RegisterTask(p,life);records.at(p).registered=true;
                tasks.AddTask(context,p,"",{ReadWord(timing),std::bit_cast<float>(ReadWord(timing+4)),std::bit_cast<float>(ReadWord(timing+8))});},
            [this](std::uint32_t collection,std::uint32_t task){AppendTaskPointer(collection,task);},
            [this](std::uint32_t previous){ReverseTask(previous);},
            [this](std::uint32_t p){return startRollback->SpawnRuntime().ConstructHelperTask(p);},
            [this](std::uint32_t context,std::uint32_t helper,std::uint32_t a,std::uint32_t b,std::uint32_t c){startRollback->SpawnRuntime().AddHelperTask(context,helper,a,b,c);},
            [this](std::uint32_t helper,std::uint32_t object){startRollback->SpawnRuntime().SetHelperOwner(helper,object);},
            [this](std::uint32_t context){startRollback->SpawnRuntime().MarkProcessed(context);}
        });
    }
    void Destruct(std::uint32_t p) {
        if (IsTransformTask(records.at(p).type)) DestructTransform(p,records.at(p).type);
        else if(records.at(p).type == 19) (void)TimeWaitTask::Destruct(p,waitRuntime);
        else if(records.at(p).type == 17) (void)TouchOtherTask::Destruct(p,touchRuntime);
        else if(records.at(p).type == 15) (void)ActiveObjectTask::Destruct(p,*activeServices);
        else if(records.at(p).type == 13 || records.at(p).type == 14) moveServices->BaseDestruct(p);
        else if(records.at(p).type == 11 || records.at(p).type == 12) moveServices->BaseDestruct(p);
        else if(records.at(p).type == 2) scriptServices->Destruct(p);
        else if(records.at(p).type == 20) (void)CameraQuakeTask::Destruct(p,*quakeServices);
        else if(records.at(p).type == 21) (void)CameraQuakeTerminateTask::Destruct(p,*quakeServices);
        else if (records.at(p).type == 3) (void)ActionTaskObject::Destruct(p, action);
        else (void)GetItemTask::Destruct(p, reward);
        views.UnbindTask(p); memory.UnmapBorrowed(p); records.erase(p);
    }
    void Clear() {
        (void)tasks.ClearTaskContainer(owner + 0x258);
        (void)tasks.ClearTaskContainer(owner + 0x268);
        while (!records.empty()) {
            const auto p=records.begin()->first;
            if(records.begin()->second.registered)tasks.DeleteTask(p,1);
            else if(records.begin()->second.type==19){if(records.begin()->second.constructed)(void)TimeWaitTask::Destruct(p,waitRuntime);FreeWaitStorage(p);}
            else {if(records.begin()->second.constructed)DestructTransform(p,records.begin()->second.type);FreeTransformStorage(p);}
        }
        if(startRollback)startRollback->ClearOrphans();
        WriteWord(owner + 0x2a8, ReadWord(owner + 0x2a4));
    }
    std::uint32_t ReadWord(std::uint32_t p) override { return memory.ReadDword(p); }
    void WriteWord(std::uint32_t p, std::uint32_t v) override { memory.WriteDword(p, v); }
    void WriteFloat(std::uint32_t p, float v) override { WriteWord(p, std::bit_cast<std::uint32_t>(v)); }
    std::uint32_t AllocateMemory(std::uint32_t n) { return memory.Allocate(n); }
    void FreeMemory(std::uint32_t p) { if (p) (void)memory.Free(p); }
    void ClearPrimaryTasks(std::uint32_t p) override {
        Require(p == owner + 0x258, "foreign primary task collection"); (void)tasks.ClearTaskContainer(p);
    }
    void EraseTaskPointerRange(std::uint32_t p, std::uint32_t begin, std::uint32_t end) override {
        Require(p == owner + 0x2a0 && begin == ReadWord(p + 4) && end == ReadWord(p + 8) && end >= begin,
                "foreign Machine task pointer range"); WriteWord(p + 8, begin);
    }
    std::uint32_t GetMachineConfigNode(std::uint32_t p) override { Object(p); return 1; }
    std::uint32_t FindXmlChild(std::uint32_t p, std::string_view name) override {
        for (const auto& child : Node(p).children) if (child.name == name) return Identity(child);
        return 0;
    }
    std::int32_t XmlChildCount(std::uint32_t p) override {
        const auto size = Node(p).children.size();
        Require(size <= static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()), "Machine XML child budget");
        return static_cast<std::int32_t>(size);
    }
    std::uint32_t XmlChildAt(std::uint32_t p, std::int32_t k) override {
        Require(k >= 0, "negative Machine XML child"); return Identity(Node(p).children.at(k));
    }
    std::int32_t ReadXmlInt(std::uint32_t p, std::string_view key, std::int32_t fallback) override {
        const auto* a = Node(p).FindAttribute(key); return a ? a->ToInt(fallback) : fallback;
    }
    float ReadXmlFloat(std::uint32_t p, std::string_view key, float fallback) override {
        const auto* a = Node(p).FindAttribute(key); return a ? a->ToFloat(fallback) : fallback;
    }
    std::string ReadXmlString(std::uint32_t p, std::string_view key, std::string_view fallback) override {
        const auto* a = Node(p).FindAttribute(key);
        const auto* text = a ? std::get_if<std::string>(&a->value) : nullptr;
        return text ? *text : std::string(fallback);
    }
    std::uint32_t CreateTask(std::int32_t type) override {
        if(type==16 || type==6){EnsureStartRollback();return startRollback->Create(type);}
        if(type==20 || type==21){EnsureMoveServices();if(!quakeServices)quakeServices=std::make_unique<MachineQuakeRuntime>(*moveServices,services.quake);
            Record record{};record.type=type;record.quake=std::make_shared<Image<5>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.quake.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.quake->base);bound=true;if(type==20)(void)CameraQuakeTask::Construct(p,*quakeServices);else (void)CameraQuakeTerminateTask::Construct(p,*quakeServices);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed){if(type==20)(void)CameraQuakeTask::Destruct(p,*quakeServices);else (void)CameraQuakeTerminateTask::Destruct(p,*quakeServices);}if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}}
        if(type==2){EnsureMoveServices();if(!scriptServices){auto script=services.script;
            script.spawn.allocate=[this](auto n){return memory.Allocate(n);};script.spawn.allocate_helper=[this](auto n){return startRollback->SpawnRuntime().AllocateMemory(n);};
            script.spawn.free=[this](auto p){if(!p)return;if(startRollback->Owns(p))startRollback->SpawnRuntime().FreeMemory(p);else (void)memory.Free(p);};
            script.spawn.notify_previous=[this](auto p){ReverseTask(p);};script.spawn.construct_helper=[this](auto p){return startRollback->SpawnRuntime().ConstructHelperTask(p);};
            script.spawn.add_helper=[this](auto c,auto p,auto a,auto b,auto d){startRollback->SpawnRuntime().AddHelperTask(c,p,a,b,d);};script.spawn.set_helper_owner=[this](auto p,auto o){startRollback->SpawnRuntime().SetHelperOwner(p,o);};script.spawn.mark_processed=[this](auto c){startRollback->SpawnRuntime().MarkProcessed(c);};
            scriptServices=std::make_unique<MachineScriptRuntime>(*moveServices,std::move(script));}
            Record record{};record.type=2;record.script=std::make_shared<Image<8>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.script.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.script->base);bound=true;scriptServices->Construct(p);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)scriptServices->Destruct(p);if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}}
        if(type==11 || type==12){EnsureMoveServices();if(!cameraServices)cameraServices=std::make_unique<MachineCameraRuntime>(services.camera);
            Record record{};record.type=type;record.camera=std::make_shared<Image<10>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.camera.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.camera->base);bound=true;moveServices->BaseConstruct(p);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)moveServices->BaseDestruct(p);if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}}
        if(type==13 || type==14){EnsureMoveServices();if(!controlServices)controlServices=std::make_unique<MachineControlRuntime>(memory,views,tasks,services.control);
            Record record{};record.type=type;record.control=std::make_shared<Image<2>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.control.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.control->base);bound=true;if(type==13)(void)LockControlTask::Construct(p,*controlServices);else (void)UnlockControlTask::Construct(p,*controlServices);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)moveServices->BaseDestruct(p);if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}}
        if(type==15){
            EnsureMoveServices();
            if(!activeServices){
                MachineMoveSpawnCallbacks spawn;
                spawn.allocate=[this](auto n){return memory.Allocate(n);};
                spawn.allocate_helper=[this](auto n){return startRollback->SpawnRuntime().AllocateMemory(n);};
                spawn.free=[this](auto p){if(!p)return;if(startRollback->Owns(p))startRollback->SpawnRuntime().FreeMemory(p);else (void)memory.Free(p);};
                spawn.notify_previous=[this](auto p){ReverseTask(p);};
                spawn.construct_helper=[this](auto p){return startRollback->SpawnRuntime().ConstructHelperTask(p);};
                spawn.add_helper=[this](auto c,auto p,auto a,auto b,auto d){startRollback->SpawnRuntime().AddHelperTask(c,p,a,b,d);};
                spawn.set_helper_owner=[this](auto p,auto o){startRollback->SpawnRuntime().SetHelperOwner(p,o);};
                spawn.mark_processed=[this](auto c){startRollback->SpawnRuntime().MarkProcessed(c);};
                activeServices=std::make_unique<MachineActiveObjectRuntime>(*moveServices,MachineActiveObjectServices{services.active_find,services.active_remove,services.active_add,services.active_control,std::move(spawn)});
            }
            Record record{};record.type=15;record.active=std::make_shared<Image<8>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.active.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.active->base);bound=true;(void)ActiveObjectTask::Construct(p,*activeServices);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)(void)ActiveObjectTask::Destruct(p,*activeServices);if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}
        }
        if(type==17){EnsureMoveServices();Require(services.find_touch_target && services.touch_target && services.touch_target_done && services.touch_target_visible,"Machine TouchOther services unavailable");
            Record record{};record.type=17;record.touch=std::make_shared<Image<8>>();const auto p=memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.touch.get(),1)));bool bound=false,constructed=false;
            try{views.BindTask(p,record.touch->base);bound=true;(void)TouchOtherTask::Construct(p,touchRuntime);constructed=true;record.constructed=true;records.emplace(p,record);tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)(void)TouchOtherTask::Destruct(p,touchRuntime);if(bound)views.UnbindTask(p);memory.UnmapBorrowed(p);records.erase(p);throw;}}
        if(type==19){EnsureMoveServices();const auto p=AllocateWaitStorage();bool constructed=false;
            try{(void)TimeWaitTask::Construct(p,waitRuntime);constructed=true;records.at(p).constructed=true;tasks.RegisterTask(p,life);records.at(p).registered=true;return p;}
            catch(...){if(constructed)(void)TimeWaitTask::Destruct(p,waitRuntime);FreeWaitStorage(p);throw;}}
        if(IsTransformTask(type)){
            EnsureMoveServices();const auto p=AllocateTransformStorage(type);bool constructed=false;
            try{
                if(type==1)(void)RotateTask::Construct(p,*moveServices);
                else if(type==10)(void)MovementTask::Construct(p,*moveServices);
                else if(type==22)(void)MoveSelfRotateTask::Construct(p,*moveServices);
                else if(type==18)(void)EvenRotateTask::Construct(p,even);
                else (void)MoveTask::Construct(p,*moveServices);
                constructed=true;records.at(p).constructed=true;
                tasks.RegisterTask(p,life);records.at(p).registered=true;return p;
            }catch(...){if(constructed)DestructTransform(p,type);FreeTransformStorage(p);throw;}
        }
        if(!(type == 3 || (type >= 7 && type <= 9)))throw std::logic_error("Machine task factory kind is not composed: "+std::to_string(type));
        Record record{};record.type=type; std::uint32_t p;
        if (type == 3) {
            record.action = std::make_shared<Image<8>>();
            p = memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.action.get(), 1)));
        } else {
            record.reward = std::make_shared<Image<6>>();
            p = memory.MapBorrowedBytes(std::as_writable_bytes(std::span(record.reward.get(), 1)));
        }
        bool bound = false, constructed = false;
        try {
            auto& state = type == 3 ? record.action->base : record.reward->base;
            views.BindTask(p, state); bound = true;
            if (type == 3) (void)ActionTaskObject::Construct(p, action);
            else (void)GetItemTask::Construct(p, reward);
            constructed = true;
            // Retain the local reference through registration failure so the
            // mapped typed representation survives destructor/unmap cleanup.
            records.emplace(p, record);
            tasks.RegisterTask(p, life);records.at(p).registered=true;
            return p;
        } catch (...) {
            if (constructed) {
                if (type == 3) (void)ActionTaskObject::Destruct(p, action);
                else (void)GetItemTask::Destruct(p, reward);
            }
            if (bound) views.UnbindTask(p);
            memory.UnmapBorrowed(p); records.erase(p); throw;
        }
    }
    void RegisterTask(std::uint32_t container, std::uint32_t p, const GobMachineTaskDefinition& d) override {
        Require(container == owner + 0x258 && ((startRollback && startRollback->Owns(p)) ||
                (records.contains(p) && records.at(p).type == d.type)), "Machine task registration owner/kind");
        const char* name = d.type == 20 ? "palGameOMTask_cameraQuake" : d.type == 21 ? "palGameOMTask_cameraQuakeTerminate" : d.type == 2 ? "palGameOMTask_script" : d.type == 11 ? "palGameOMTask_camera" : d.type == 12 ? "palGameOMTask_cameraAutoSeek" : d.type == 13 ? "palGameOMTask_lockControl" : d.type == 14 ? "palGameOMTask_unlockControl" : d.type == 15 ? "palGameOMTask_activeObject" : d.type == 17 ? "palGameOMTask_touch_other" : d.type == 19 ? "palGameOMTask_time_wait" : d.type == 0 ? "palGameOMTask_move" : d.type == 16 ? "palGameOMTask_start" : d.type == 6 ? "palGameOMTask_rollback" : d.type == 3 ? "palGameOMTask_action" : d.type == 7 ? "palGameOMTask_getitem_property" :
                           d.type == 8 ? "palGameOMTask_getitem_equipment" : "palGameOMTask_getitem_money";
        if(d.type==1)name="palGameOMTask_rotate";
        if(d.type==10)name="palGameOMTask_movment";
        if(d.type==22)name="palGameOMTask_moveAndSelfRot";
        if(d.type==18)name="palGameOMTask_evenRotate";
        tasks.AddTask(container, p, name, {static_cast<std::uint32_t>(d.wait_mode), d.wait_time, d.expect_time});
    }
    void InitializeTask(std::uint32_t p, std::uint32_t o, std::uint32_t context, const GobMachineTaskDefinition& d) override {
        Object(o); Require(context == owner + 0x268, "Machine task initialization context");
        if(startRollback && startRollback->Owns(p)){startRollback->Initialize(p,d);return;}
        Require(records.contains(p) && records.at(p).type==d.type,"Machine task initialization owner/kind");
        const auto word = [&](unsigned k) { return static_cast<std::uint32_t>(std::get<std::int32_t>(d.parameters.at(k).value)); };
        if(d.type==20){(void)CameraQuakeTask::Initialize(p,owner,std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(2).value)),std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(1).value)),std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(0).value)),context,*quakeServices);return;}
        if(d.type==21){(void)GomTaskOwnerContext::InitializePlain(p,owner,context,*quakeServices);return;}
        if(d.type==2){const auto& name=std::get<std::string>(d.parameters.at(1).value);const auto text=memory.Allocate(static_cast<std::uint32_t>(name.size()+1));
            try{for(std::size_t i=0;i<=name.size();++i)memory.WriteByte(text+static_cast<std::uint32_t>(i),name[i]);scriptServices->Initialize(p,owner,text,word(0),context);}catch(...){(void)memory.Free(text);throw;}(void)memory.Free(text);return;}
        if(d.type==13 || d.type==14){WriteWord(p+0x40,owner);return;}
        if(d.type==11){auto& record=records.at(p);record.cameraName=std::get<std::string>(d.parameters.at(1).value);record.cameraSeek=word(0)!=0;WriteWord(p+0x40,owner);WriteWord(p+0x60,context);return;}
        if(d.type==12){WriteWord(p+0x40,owner);WriteWord(p+0x44,context);return;}
        if(d.type==15){const auto& name=std::get<std::string>(d.parameters.at(1).value);const auto text=memory.Allocate(static_cast<std::uint32_t>(name.size()+1));
            try{for(std::size_t i=0;i<=name.size();++i)memory.WriteByte(text+static_cast<std::uint32_t>(i),name[i]);(void)ActiveObjectTask::Initialize(p,owner,text,word(0),context,*activeServices);}catch(...){(void)memory.Free(text);throw;}(void)memory.Free(text);return;}
        if(d.type==17){const auto& name=std::get<std::string>(d.parameters.at(1).value);const auto text=memory.Allocate(static_cast<std::uint32_t>(name.size()+1));
            try{for(std::size_t i=0;i<=name.size();++i)memory.WriteByte(text+static_cast<std::uint32_t>(i),name[i]);(void)TouchOtherTask::Initialize(p,owner,text,word(0),context,touchRuntime);}catch(...){(void)memory.Free(text);throw;}(void)memory.Free(text);return;}
        if(d.type==19){(void)TimeWaitTask::Initialize(p,owner,std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(2).value)),context,waitRuntime);return;}
        if(d.type==18){
            const auto& sound=std::get<std::string>(d.parameters.at(0).value);
            const auto& effect=std::get<std::string>(d.parameters.at(2).value);
            if(!sound.empty())Require(moveServices->AudioBound(),"Machine even rotation sound unavailable");
            if(!effect.empty())Require(services.effects && services.effect_position,"Machine even rotation effect unavailable");
            const auto speed=std::get<float>(d.parameters.at(4).value);
            Require(std::isfinite(speed),"invalid Machine even rotation speed");
            const TemporaryTaskText soundText(memory,sound),effectText(memory,effect);
            (void)EvenRotateTask::Initialize(p,owner,std::bit_cast<std::uint32_t>(speed),soundText.address,word(1),effectText.address,word(3),context,even);return;
        }
        if(d.type==1 || d.type==10 || d.type==22){
            const unsigned soundIndex=d.type==1?4u:6u;
            const auto& sound=std::get<std::string>(d.parameters.at(soundIndex).value);
            const auto& effect=std::get<std::string>(d.parameters.at(soundIndex+2).value);
            if(!sound.empty())Require(moveServices->AudioBound(),"Machine transform sound service is unavailable");
            if(!effect.empty())Require(services.effects && services.effect_position,"Machine transform effect service is unavailable");
            Require(std::isfinite(d.expect_time)&&d.expect_time>0,"invalid Machine transform duration");
            const TemporaryTaskText soundText(memory,sound),effectText(memory,effect);
            const auto vector=[&](unsigned i){
                return MoveTaskVector{std::get<float>(d.parameters.at(i).value),
                    std::get<float>(d.parameters.at(i+1).value),std::get<float>(d.parameters.at(i+2).value)};
            };
            const auto duration=std::bit_cast<std::uint32_t>(d.expect_time);
            if(d.type==1)(void)RotateTask::Initialize(p,owner,duration,vector(1),
                soundText.address,word(5),effectText.address,word(7),context,*moveServices);
            else if(d.type==22)(void)MoveSelfRotateTask::Initialize(p,owner,duration,vector(0),vector(3),word(10),
                std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(11).value)),
                soundText.address,word(7),effectText.address,word(9),context,*moveServices);
            else (void)MovementTask::Initialize(p,owner,duration,vector(0),vector(3),
                soundText.address,word(7),effectText.address,word(9),context,*moveServices);
            return;
        }
        if(d.type==0){
            const auto& sound=std::get<std::string>(d.parameters.at(4).value);
            if(!sound.empty())Require(moveServices->AudioBound(),"Machine Move0 sound service is unavailable");
            const auto& effect=std::get<std::string>(d.parameters.at(6).value);
            if(!effect.empty())Require(services.effects && services.effect_position,"Machine Move0 effect service is unavailable");
            const auto target=memory.Allocate(12);
            const auto soundText=sound.empty()?0u:memory.Allocate(static_cast<std::uint32_t>(sound.size()+1));
            const auto effectText=effect.empty()?0u:memory.Allocate(static_cast<std::uint32_t>(effect.size()+1));
            try{for(unsigned i=0;i<3;++i)memory.WriteDword(target+i*4,std::bit_cast<std::uint32_t>(std::get<float>(d.parameters.at(i+1).value)));
                for(std::size_t i=0;i<sound.size();++i)memory.WriteByte(soundText+static_cast<std::uint32_t>(i),sound[i]);
                if(soundText)memory.WriteByte(soundText+static_cast<std::uint32_t>(sound.size()),0);
                for(std::size_t i=0;i<effect.size();++i)memory.WriteByte(effectText+static_cast<std::uint32_t>(i),effect[i]);
                if(effectText)memory.WriteByte(effectText+static_cast<std::uint32_t>(effect.size()),0);
                (void)MoveTask::Initialize(p,owner,std::bit_cast<std::uint32_t>(d.expect_time),target,soundText,word(5),effectText,word(7),context,*moveServices);
                records.at(p).moveLease=std::make_shared<MachineMoveRuntime>(*moveServices,p,owner);
            }catch(...){if(soundText)(void)memory.Free(soundText);if(effectText)(void)memory.Free(effectText);(void)memory.Free(target);throw;}
            if(soundText)(void)memory.Free(soundText);
            if(effectText)(void)memory.Free(effectText);
            (void)memory.Free(target);
            return;
        }
        if (d.type == 3) {
            const auto& name = std::get<std::string>(d.parameters.at(1).value);
            const auto text = memory.Allocate(static_cast<std::uint32_t>(name.size() + 1));
            try {
                for (std::size_t k = 0; k <= name.size(); ++k) memory.WriteByte(text + static_cast<std::uint32_t>(k), name[k]);
                (void)ActionTaskObject::Initialize(p, owner, word(0), text, context, action);
            } catch (...) { (void)memory.Free(text); throw; }
            (void)memory.Free(text);
        } else GetItemTask::InitializeMachineReward(p, owner, d.type, d.type == 9 ? 0 : word(0),
                                                    d.type == 9 ? word(0) : word(1), context, reward);
    }
    void AppendTaskPointer(std::uint32_t p, std::uint32_t task) override {
        Require(p == owner + 0x2a0 && (records.contains(task) || (startRollback && startRollback->Owns(task))), "foreign Machine pointer append");
        TaskPointerCollection::Append(p, task, *this);
    }
    float RandomWaitDuration(float minimum, float maximum) override { Require(bool(services.random_wait),"Machine random-wait factory not composed");return services.random_wait(minimum,maximum); }

    struct InventoryRuntime final : IGobMachineInventoryRuntime {
        Impl& h; explicit InventoryRuntime(Impl& host) : h(host) {}
        std::uint32_t MachineConfigNode(std::uint32_t p) override { return h.GetMachineConfigNode(p); }
        std::uint32_t FindCondition(std::uint32_t p, std::uint32_t previous) override {
            const auto& parent = h.Node(p);
            if (!previous) return h.FindXmlChild(p, "PAL4_GameObject-machine-condition");
            if (h.Node(previous).name != "PAL4_GameObject-machine-condition") return 0;
            // Native NextChild delegates FindNextChildByName: preserve the
            // previous node's name, including across unrelated siblings.
            bool found = false;
            for (const auto& child : parent.children) {
                if (found && child.name == h.Node(previous).name) return h.Identity(child);
                if (&child == &h.Node(previous)) found = true;
            }
            return 0;
        }
        std::int32_t ReadConditionInt(std::uint32_t p, std::string_view key, std::int32_t f) override { return h.ReadXmlInt(p, key, f); }
        std::uint32_t FindInventoryItem(std::int32_t id, std::uint32_t type) override { return h.inventory_backend.FindInventoryItem(id, type); }
        std::int32_t ItemCount(std::uint32_t p) override { return h.inventory_backend.ItemCount(p); }
        bool CreateHintWindow() override { return h.inventory_backend.CreateHintWindow(); }
        std::string PropertyName(std::int32_t id) override { return h.inventory_backend.PropertyName(id); }
        std::string InventoryItemName(std::uint32_t p) override { return h.inventory_backend.InventoryItemName(p); }
        std::string FormatGameHint(std::uint32_t id, std::string_view text, std::int32_t n) override { return h.inventory_backend.FormatGameHint(id, text, n); }
        void RemoveInventoryItem(std::int32_t id, std::int32_t count) override { h.inventory_backend.RemoveInventoryItem(id, count); }
        void ShowHint(std::string_view text, float x, float y, float duration, std::uint32_t a, std::uint32_t b) override { h.inventory_backend.ShowHint(text, x, y, duration, a, b); }
    } inventory{*this};
    struct TriggerRuntime final : IGobMachineTriggerRuntime {
        Impl& h; explicit TriggerRuntime(Impl& host) : h(host) {}
        std::uint32_t ReadWord(std::uint32_t p) override { return h.ReadWord(p); }
        void WriteWord(std::uint32_t p, std::uint32_t v) override { h.WriteWord(p, v); }
        std::uint32_t MovementAdapterRoot() override { throw std::logic_error("Machine movement reset not composed"); }
        void SetClumpRenderCallback(std::uint32_t, std::uint32_t) override { throw std::logic_error("Machine movement reset not composed"); }
        std::uint32_t ForwardMovementSlot84(std::uint32_t) override { throw std::logic_error("Machine movement reset not composed"); }
        void ClearTaskCollection(std::uint32_t p) override { h.Container(p); (void)h.tasks.ClearTaskContainer(p); }
        std::uint32_t CheckAndConsumeInventoryConditions(std::uint32_t p) override { h.Object(p); return GobMachine::CheckAndConsumeInventoryConditions(p, h.inventory); }
        std::uint32_t StartTaskRun(std::uint32_t p) override { h.Object(p); return GobMachine::BuildAndStartTaskRun(p, h); }
        void MarkEventProcessed(std::uint32_t p) override { h.Container(p); (void)h.tasks.BeginWaiting(p); }
        std::string ArenaName() override { return h.services.arena; }
        std::string SceneName() override { return h.services.scene; }
        std::string ObjectName(std::uint32_t p) override {
            Require(p && p == h.ReadWord(h.owner + 4), "foreign Machine name identity");
            std::string text;
            for (std::uint32_t k = 0; k < 4096; ++k) {
                const auto c = h.memory.ReadByte(p + k);
                if (!c) return text;
                text.push_back(static_cast<char>(c));
            }
            throw std::length_error("Machine object name budget");
        }
        std::uint32_t Crc32(const std::string& text) override {
            LegacyCrc32 crc; return crc.ComputeAndStore(reinterpret_cast<const std::uint8_t*>(text.data()), static_cast<std::uint32_t>(text.size()));
        }
        void DispatchGameEvent(std::uint32_t crc) override { h.services.game_event(crc); }
        std::uint32_t ReleaseEventNameBuffer() override { return 0; }
    } trigger{*this};
};
MachineTaskOwner::MachineTaskOwner(ObjectMemory& m, TaskStateViews& v, ScriptObjectTaskRuntime& t,
    std::uint32_t o, const BinaryXmlNode& c, MachineActionRuntime& a, MachineRewardRuntime& r,
    IGobMachineInventoryRuntime& i, MachineTriggerServices s)
    : impl_(std::make_unique<Impl>(m, v, t, o, c, a, r, i, std::move(s))) {}
MachineTaskOwner::~MachineTaskOwner() { impl_->Clear(); }
std::uint32_t MachineTaskOwner::Build() {
    auto& h = *impl_; Require(!h.busy && !h.failed, "Machine task owner is reentrant or failed"); h.busy = true;
    struct Guard { bool& flag; ~Guard() { flag = false; } } guard{h.busy};
    try { return GobMachine::BuildAndStartTaskRun(h.owner, h); } catch (...) { h.failed = true; throw; }
}
std::uint32_t MachineTaskOwner::Trigger() {
    auto& h = *impl_; Require(!h.busy && !h.failed, "Machine task owner is reentrant or failed"); h.busy = true;
    struct Guard { bool& flag; ~Guard() { flag = false; } } guard{h.busy};
    try { return GobMachineTrigger::TryStartTaskRun(h.owner, h.trigger); } catch (...) { h.failed = true; throw; }
}
void MachineTaskOwner::Clear() { Require(!impl_->busy, "clear during Machine task build/trigger"); impl_->Clear(); }
bool MachineTaskOwner::Failed() const { return impl_->failed; }
std::size_t MachineTaskOwner::LiveTasks() const { return impl_->records.size(); }
} // namespace pal4::portable
