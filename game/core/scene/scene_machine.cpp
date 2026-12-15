#include "core/scene/scene_machine.h"
#include "core/scene/machine_action_runtime.h"
#include "core/characters/actor_playback.h"
#include "core/objects/object_memory.h"
#include "core/tasks/task_state_views.h"
#include "core/scripting/script_object_task_runtime.h"
#include "core/scene/gob_machine.h"
#include "core/scene/gob_machine_control.h"
#include "core/resources/binary_xml_config.h"
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
void Require(bool value, const char* text) { if (!value) throw std::logic_error(text); }
struct Image {
    std::array<std::uint32_t, 0x1dc / 4> prefix{};
    std::array<std::uint32_t, 31> animation{};
    GomTaskContainerState primary{}, context{};
    std::array<std::uint32_t, (0x2dc - 0x278) / 4> tail{}; // Includes GobLocalFloat helper/touch fields.
};
static_assert(sizeof(Image) == 0x2dc && offsetof(Image, primary) == 0x258 && offsetof(Image, context) == 0x268);
}
struct SceneMachine::Impl {
    Image image;
    ObjectMemory memory;
    TaskStateViews views{memory};
    ScriptObjectTaskRuntime tasks{memory, views};
    std::uint32_t id{}, name{}, action_name{};
    ActorPlayback* playback{};
    std::uint64_t binding{};
    bool active{}, failed{};
    std::unique_ptr<MachineActionRuntime> action;
    std::unique_ptr<MachineRewardRuntime> reward;
    std::unique_ptr<MachineTaskOwner> owner;
    std::unique_ptr<MachineFrame> frame;
    template<class F> decltype(auto) Run(F operation) {
        Require(!active && !failed, "Machine scene mutation is reentrant or failed");active=true;
        struct Guard { bool& value; ~Guard(){value=false;} } guard{active};
        try { return operation(); } catch (...) { failed=true;throw; }
    }
    Impl(ObjectMemory& domain,std::string_view text):memory(domain,SharedObjectMemoryTag{}) {
        Require(!text.empty() && text.size() < 4096 && text.find('\0') == text.npos, "invalid Machine object name");
        id = memory.MapBorrowedBytes(std::as_writable_bytes(std::span(&image, 1)));
        name = Text(text); memory.WriteDword(id + 4, name);
        views.BindContainer(id + 0x258, image.primary); views.BindContainer(id + 0x268, image.context);
        tasks.InitializeTaskContainer(id + 0x258); tasks.InitializeTaskContainer(id + 0x268);
        memory.WriteDword(id, GobMachine::kVtable);
        memory.WriteDword(id + 0x1dc, GobMachine::kStateVtable);
    }
    std::uint32_t Text(std::string_view text) {
        Require(text.size() < 4096 && text.find('\0') == text.npos, "Machine text budget");
        const auto p = memory.Allocate(static_cast<std::uint32_t>(text.size() + 1));
        for (std::size_t k = 0; k < text.size(); ++k) memory.WriteByte(p + static_cast<std::uint32_t>(k), text[k]);
        memory.WriteByte(p + static_cast<std::uint32_t>(text.size()), 0); return p;
    }
    ~Impl() {
        frame.reset(); owner.reset(); reward.reset(); action.reset();
        if (binding) Require(playback->UnbindAnimationImage(binding), "retired Machine animation image was overwritten");
        const auto pointers = memory.ReadDword(id + 0x2a4);
        if (pointers) (void)memory.Free(pointers);
        (void)tasks.DestroyTaskContainer(id + 0x268); (void)tasks.DestroyTaskContainer(id + 0x258);
        views.UnbindContainer(id + 0x268); views.UnbindContainer(id + 0x258);
        memory.UnmapBorrowed(id); if (action_name) (void)memory.Free(action_name); (void)memory.Free(name);
        Require(memory.OwnedAllocationCount()==0,"Machine scene owner leaked logical storage");
    }
};
SceneMachine::SceneMachine(ObjectMemory& memory,std::string_view name) : impl_(std::make_unique<Impl>(memory,name)) {}
SceneMachine::~SceneMachine() = default;
std::uint32_t SceneMachine::LogicalAddress() const noexcept{return impl_->id;}
std::uint32_t SceneMachine::Read(std::uint32_t offset) const {
    Require(offset % 4 == 0 && offset < sizeof(Image), "Machine read outside image");
    return impl_->memory.ReadDword(impl_->id + offset);
}
void SceneMachine::Write(std::uint32_t offset, std::uint32_t value) {
    Require(offset % 4 == 0 && offset < sizeof(Image), "Machine write outside image");
    impl_->memory.WriteDword(impl_->id + offset, value);
}
void SceneMachine::BindPlayback(ActorPlayback& playback, std::uint32_t clump) {
    auto& s = *impl_; Require(!s.playback && !s.binding, "Machine already owns playback binding");
    const auto binding = playback.BindAnimationImage(s.image.animation, s.id + 0x1dc, clump);
    s.playback = &playback; s.binding = binding;
}
void SceneMachine::FinalizeAnimation() {
    auto& s=*impl_;
    Require(!s.owner,"Machine animation finalization after task binding");
    if(s.playback){
        s.playback->SetPause(true);
        s.playback->SetRestart(false);
        return;
    }
    // Original 5A015A/163 also sets these when the model has no TAB.
    s.image.animation[19]=1;
    s.image.animation[17]=0;
}
void SceneMachine::ApplyConfiguration(const BinaryXmlNode& root, std::string_view section) {
    auto& s = *impl_; RequireMutationBoundary();
    // Obstacle's original reload reuses its retained task definitions while
    // applying the machine metadata to the existing object.
    Require(!s.owner || section=="PAL4_GameObject-obstacle","cannot replace live Machine configuration");
    // XML identities belong to the configuration adapter's indexed tree, not
    // host pointers. Root1 is the actual document consumed in this pass.
    s.memory.WriteDword(s.id+0x1c0,1);
    struct Runtime final : IGobMachineConfigRuntime {
        Impl& h; std::vector<const BinaryXmlNode*> nodes;
        std::string_view section;
        Runtime(Impl& state, const BinaryXmlNode& root, std::string_view config_section)
            : h(state), section(config_section) { Index(root); }
        std::string_view MachineConfigSection() const override { return section; }
        void Index(const BinaryXmlNode& n) { nodes.push_back(&n); for (const auto& c : n.children) Index(c); }
        const BinaryXmlNode& Node(std::uint32_t p) { Require(p && p <= nodes.size(), "foreign Machine config identity"); return *nodes[p - 1]; }
        std::uint32_t ReadWord(std::uint32_t p) override { return h.memory.ReadDword(p); }
        void WriteWord(std::uint32_t p, std::uint32_t v) override { h.memory.WriteDword(p, v); }
        std::uint32_t FindXmlChild(std::uint32_t p, std::string_view name) override {
            for (const auto& c : Node(p).children) if (c.name == name)
                for (std::size_t k = 0; k < nodes.size(); ++k) if (nodes[k] == &c) return static_cast<std::uint32_t>(k + 1);
            return 0;
        }
        // The creating scene already applies shared GobObjectBase parameters
        // before this derived-config pass; it owns those actual scalar fields.
        void ApplyBaseParameters(std::uint32_t p) override { Require(p == h.id, "foreign Machine base config"); }
        std::int32_t ReadXmlInt(std::uint32_t p, std::string_view name, std::int32_t fallback) override {
            const auto* a = Node(p).FindAttribute(name); return a ? a->ToInt(fallback) : fallback;
        }
        std::int32_t XmlChildCount(std::uint32_t p) override { return static_cast<std::int32_t>(Node(p).children.size()); }
        std::uint32_t XmlChildAt(std::uint32_t p, std::int32_t index) override {
            const auto& child = Node(p).children.at(index);
            for (std::size_t k = 0; k < nodes.size(); ++k) if (nodes[k] == &child) return static_cast<std::uint32_t>(k + 1);
            throw std::logic_error("Machine child identity absent");
        }
        std::string ReadXmlString(std::uint32_t p, std::string_view key, std::string_view fallback) override {
            const auto* a = Node(p).FindAttribute(key); const auto* text = a ? std::get_if<std::string>(&a->value) : nullptr;
            return text ? *text : std::string(fallback);
        }
        void AssignActionName(std::uint32_t p, std::string_view text) override {
            Require(p == h.id + 0x2bc, "foreign Machine stored action name");
            const auto data = h.Text(text);
            if (h.action_name) (void)h.memory.Free(h.action_name);
            h.action_name = data;
            // The modern owner stores the actual name bytes. It does not
            // reconstruct the original CRT allocator/refcount implementation.
            WriteWord(p + 4, data); WriteWord(p + 8, static_cast<std::uint32_t>(text.size()));
            WriteWord(p + 12, static_cast<std::uint32_t>(text.size()));
        }
    } runtime(s, root, section);
    (void)GobMachine::LoadMainConfigAndTaskFlags(s.id, runtime);
}
void SceneMachine::RestoreSavedState(const BinaryXmlNode& root,const std::function<void(std::uint32_t)>& base_visible) {
    auto& s=*impl_;RequireMutationBoundary();
    Require(root.name=="soGOBMachine", "invalid saved Machine node");
    // GobMachine::ApplyStateSnapshotEvent: disabled snapshot application is
    // intentionally ignored by the original owner, including animation flags.
    if(!Read(0x1a4))return;
    const auto word=[&](std::string_view key,std::uint32_t fallback){const auto* a=root.FindAttribute(key);return a?a->ToInt(fallback):fallback;};
    const auto number=[&](std::string_view key){const auto* a=root.FindAttribute(key);const auto f=a?a->ToFloat(0):0;Require(std::isfinite(f),"non-finite Machine save transform");return f;};
    const auto* a=root.FindAttribute("valActionName");const auto* text=a?std::get_if<std::string>(&a->value):nullptr;
    Require(text,"saved Machine action name absent");
    SetVisible(word("valVisible",0),base_visible);
    Write(0x198,word("researchNum",0));
    for(unsigned k=0;k<3;++k){
        const std::array<std::string_view,3> pos{"valPosX","valPosY","valPosZ"},rot{"valRotX","valRotY","valRotZ"};
        Write(0xac+k*4,std::bit_cast<std::uint32_t>(number(pos[k])));
        Write(0xa0+k*4,std::bit_cast<std::uint32_t>(number(rot[k])));
    }
    Write(0x2b4,word("valHasTouched",0));Write(0x2b8,word("valHasDoAction",0));
    const auto data=s.Text(*text);if(s.action_name)(void)s.memory.Free(s.action_name);s.action_name=data;
    Write(0x2c0,data);Write(0x2c4,static_cast<std::uint32_t>(text->size()));Write(0x2c8,static_cast<std::uint32_t>(text->size()));
    if(word("valNeedSetAction",0)){
        Require(s.playback,"saved Machine playback owner missing");
        // Original 5A2F50 seeks the current clip after attempting selection.
        // A configured action absent from this model's TAB (M09/3 item102)
        // leaves its loaded default clip selected; the save keeps the action name.
        (void)s.playback->Select(*text);
        Require(s.playback->Clip()>=0,"saved Machine has no current animation");
        s.playback->Seek(s.playback->Duration());s.playback->SetPause(true);
    }
}
void SceneMachine::CaptureSavedFields(BinaryXmlNode& root) const {
    RequireMutationBoundary();
    auto& s=*impl_;
    const auto integer=[&](const char* key,std::uint32_t value) {
        root.attributes.push_back({key,1u,std::bit_cast<std::int32_t>(value)});
    };
    integer("valVisible",Read(0x184));
    integer("researchNum",Read(0x198));
    constexpr std::array names{"valPosX","valPosY","valPosZ","valRotX","valRotY","valRotZ"};
    for(unsigned axis=0;axis<3;++axis) {
        root.attributes.push_back({names[axis],2u,std::bit_cast<float>(Read(0xac+axis*4))});
        root.attributes.push_back({names[axis+3],2u,std::bit_cast<float>(Read(0xa0+axis*4))});
    }
    const auto touched=Read(0x2b4),performed=Read(0x2b8);
    integer("valHasTouched",touched);
    integer("valNeedSetAction",touched!=0 && performed!=0);
    integer("valHasDoAction",performed);
    const auto address=Read(0x2c0),length=Read(0x2c4);
    Require(length<=4095 && (!length || address),"invalid live Machine action name");
    std::string action;
    for(std::uint32_t i=0;i<length;++i)action.push_back(static_cast<char>(s.memory.ReadByte(address+i)));
    root.attributes.push_back({"valActionName",3u,std::move(action)});
}
void SceneMachine::BindTasks(const BinaryXmlNode& config, Inventory& inventory, EquipmentInventory& equipment,
    IGobMachineInventoryRuntime& conditions, MachineRewardServices services, MachineTriggerServices trigger,
    MachineFrameServices frame_services) {
    auto& s = *impl_; Require(!s.owner && !s.frame && !s.active && !s.failed, "Machine failed or tasks already bound");
    auto action = std::make_unique<MachineActionRuntime>(s.memory, s.views, s.tasks, s.id, s.playback, services.play_sound);
    // This owner uses the native factory's Destruct + typed retirement path.
    // Raw GetItemTask deleting wrappers are not exposed by SceneMachine.
    services.retire_task = [](auto) { throw std::logic_error("raw reward deleting wrapper is outside scene task ownership"); };
    auto reward = std::make_unique<MachineRewardRuntime>(s.memory, s.views, s.tasks, inventory, equipment, std::move(services));
    auto owner = std::make_unique<MachineTaskOwner>(s.memory, s.views, s.tasks, s.id, config, *action, *reward, conditions, std::move(trigger));
    frame_services.animation = [&s](float dt) { if(s.playback)s.playback->Advance(dt); };
    frame_services.trigger = [&s] { return s.owner->Trigger(); };
    auto frame = std::make_unique<MachineFrame>(s.memory, s.id, s.tasks, std::move(frame_services));
    s.action = std::move(action); s.reward = std::move(reward); s.owner = std::move(owner); s.frame = std::move(frame);
}
bool SceneMachine::TasksBound() const { return bool(impl_->owner); }
bool SceneMachine::Failed() const { return impl_->failed || (impl_->owner && (impl_->owner->Failed() || impl_->frame->Failed())); }
void SceneMachine::RequireMutationBoundary() const { Require(!impl_->active&&!Failed(),"Machine scene callback mutation is reentrant or failed"); }
std::uint32_t SceneMachine::Trigger() {
    Require(TasksBound() && !Failed(), "Machine scene tasks unavailable or failed"); return impl_->Run([&]{return impl_->owner->Trigger();});
}
void SceneMachine::Advance(float seconds) {
    auto& s = *impl_; Require(!Failed(), "Machine frame failed");
    Require(std::isfinite(seconds)&&seconds>=0,"invalid Machine scene elapsed");
    s.Run([&]{if (s.frame) (void)s.frame->Advance(seconds); else if(s.playback)s.playback->Advance(seconds);});
}
void SceneMachine::SetVisible(std::uint32_t value, const std::function<void(std::uint32_t)>& base) {
    auto& s = *impl_; Require(bool(base) && !Failed(), "Machine visibility service unavailable or failed");
    struct Runtime final : IGobMachineVisibilityRuntime {
        Impl& h; const std::function<void(std::uint32_t)>& base;
        Runtime(Impl& i, const std::function<void(std::uint32_t)>& b) : h(i), base(b) {}
        std::uint32_t ReadWord(std::uint32_t p) override { return h.memory.ReadDword(p); }
        void WriteWord(std::uint32_t p, std::uint32_t v) override { h.memory.WriteDword(p, v); }
        std::uint32_t ClearTaskCollection(std::uint32_t p) override { Require(p == h.id + 0x258 || p == h.id + 0x268, "foreign Machine visible container"); return h.tasks.ClearTaskContainer(p); }
        void SetVisible(std::uint32_t p, std::uint32_t v) override { Require(p == h.id, "foreign visible Machine"); base(v); }
        std::uint32_t TriggerTaskRun(std::uint32_t p, const std::array<float, 3>&) override {
            Require(p == h.id && bool(h.owner), "foreign auto-trigger Machine or tasks unavailable");return h.owner->Trigger();
        }
    } runtime(s, base);
    s.Run([&]{(void)GobMachine::ApplyVisibleFlagAndRepeatTrigger(s.id, value, runtime);});
}
void SceneMachine::WriteReport(std::ostream& out) const {
    const auto& s = *impl_; out << "{\"bound\":" << TasksBound() << ",\"failed\":" << Failed()
        << ",\"uses\":" << Read(0x198) << ",\"running\":" << Read(0x27c)
        << ",\"primary\":" << s.image.primary.count << ",\"context\":" << s.image.context.count
        << ",\"live\":" << (s.owner ? s.owner->LiveTasks() : 0) << '}';
}
} // namespace pal4::portable
