#include "core/combat/combat_prepare_event_owner.h"

#include "core/scripting/native_script_event_router.h"
#include "core/combat/combat_prepare_playback_services.h"
#include "core/effects/effect_tasks.h"
#include "core/resources/package.h"
#include "core/objects/object_memory.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void VerifyCameraTaskOrder() {
    using namespace pal4::portable;
    struct Camera final : EffectCameraTaskTarget {
        unsigned phase{};
        std::array<float,3> Position() const override { return {}; }
        std::array<float,3> Rotation() const override { return {}; }
        void SetPosition(std::array<float,3>,bool) override { Check(false,"unexpected move"); }
        void SetRotation(std::array<float,3>,bool) override { Check(false,"unexpected rotation"); }
        std::uint32_t TaskFacet(std::uint32_t owner,std::string_view task) const override {
            return task=="StartCameraTask" || task=="StopCameraTask" ? owner+24u : 0u;
        }
        void StartCamera() override { Check(phase++==0u,"camera started out of order"); }
        void StopCamera() override { Check(phase++==1u,"camera paused out of order"); }
        void SetLockedLookAt(bool) override { Check(false,"unexpected look-at change"); }
        bool HasSourceFrameParent() const override { Check(phase==2u,"parent inspected before pause"); return true; }
        void DetachSourceFrame() override { Check(phase++==2u,"camera detached out of order"); }
    } camera;
    std::vector<EffectTaskBinding> bindings;
    for(const auto* name:{"StartCameraTask","StopCameraTask"}) {
        EffectTaskBinding binding;
        binding.configuration.name=name;
        binding.configuration.attributes={{"Attr_Class_Name",3,std::string(name)},
            {"Attr_Task_Wait_Mode",1,std::int32_t(1)},{"Attr_Task_Wait_Time",2,0.f},
            {"Attr_Task_Expect_Time",2,0.1f}};
        binding.camera=&camera;
        bindings.push_back(std::move(binding));
    }
    EffectTasks tasks(std::move(bindings));
    for(unsigned i=0;i<180u && !tasks.Finished();++i) tasks.Advance(1.f/60.f);
    Check(tasks.Finished() && camera.phase==3u,"camera tasks did not drain through the original scheduler");
}

struct UnavailableEffects : pal4::portable::ICombatPrepareServices {
    bool Available() const noexcept override { return false; }
    std::uint32_t ReadCombatWord(std::uint32_t) override {
        throw std::logic_error("inactive prepare must not read active combat settings");
    }
    pal4::ActorManagerEffectHandle CreateEffect(
        std::uint32_t, std::uint32_t, std::uint32_t,
        std::uint32_t, std::uint32_t) override {
        throw std::logic_error("inactive prepare must not create effects");
    }
    void ResetTemporaryEffect(pal4::ActorManagerEffectHandle&) override {
        throw std::logic_error("inactive prepare must not reset effects");
    }
    std::uint32_t CreateText(std::uint32_t) override {
        throw std::logic_error("inactive prepare must not create text");
    }
    void ReleaseText(std::uint32_t) override {
        throw std::logic_error("inactive prepare must not release text");
    }
    std::uint32_t RandomIndex(std::uint32_t) override {
        throw std::logic_error("inactive prepare must not request randomness");
    }
    bool EffectStillActive(pal4::ActorManagerEffectHandle) override {
        throw std::logic_error("inactive prepare must not query effects");
    }
};

struct ControlledEffects final : UnavailableEffects {
    unsigned creates{}, releases{};
    bool Available() const noexcept override { return true; }
    std::uint32_t ReadCombatWord(std::uint32_t offset) override {
        if (offset == 492u || offset == 476u) return 1u;
        if (offset == 488u || offset == 472u) return offset;
        throw std::logic_error("unexpected effect setting");
    }
    pal4::ActorManagerEffectHandle CreateEffect(std::uint32_t, std::uint32_t name,
        std::uint32_t, std::uint32_t, std::uint32_t) override {
        Check(name == (creates == 0 ? 488u : 472u), "wrong prepare effect order");
        return {++creates, 42u};
    }
    void ResetTemporaryEffect(pal4::ActorManagerEffectHandle& h) override { h = {}; ++releases; }
    bool EffectStillActive(pal4::ActorManagerEffectHandle h) override {
        Check(h.id == 2u && h.owner == 42u, "stored effect pair did not survive temporary reset");
        return true;
    }
};
}

int main(int argc,char** argv) {
    try {
        VerifyCameraTaskOrder();
        pal4::NativeScriptEventRouter router;
        pal4::CombatSystemFrameState state;
        state.phase = 1u;
        state.inactive = 1u;
        UnavailableEffects effects;
        unsigned start_events{};
        std::uint32_t received_payload{};
        const auto start_subscription = router.Subscribe(
            router.Key("combat_start"), 3u, [&](std::uint32_t payload) {
                Check(state.phase == 2u,
                      "ActorManagerCombatPrepare did not publish phase two before combat_start");
                received_payload = payload;
                ++start_events;
            });
        pal4::portable::CombatPrepareEventOwner prepare(
            0x1000u, 0x2000u, 0x3000u, state, router,
            start_subscription, effects);

        const auto payload = prepare.Publish(-7);
        Check(payload != 0u && payload != static_cast<std::uint32_t>(-7),
              "start type must use an owned logical payload token");
        bool prepare_word_seen{};
        const auto mode_three_prepare=router.Subscribe(router.Key("combat_prepare"),3u,
            [&](std::uint32_t token) {
                Check(token==payload && prepare.ResolveStartType(token)==-7 &&
                      state.phase==2u && start_events==1u,
                      "SystemManager did not receive the live signed StartType after mode one");
                prepare_word_seen=true;
            });
        Check(router.Dispatch("combat_prepare", payload) == 2u && prepare_word_seen,
              "combat_prepare did not reach both original modes");
        Check(state.phase == 2u && start_events == 1u &&
              received_payload == payload,
              "inactive combat_prepare did not dispatch the real continuation payload");

        prepare.Release(payload);
        bool rejected_expired{};
        try { (void)prepare.ResolveStartType(payload); }
        catch(const std::invalid_argument&) { rejected_expired=true; }
        Check(rejected_expired && router.Unsubscribe(mode_three_prepare),
              "retired Combat prepare payload was readable");
        prepare.Close();
        state.phase = 1u;
        state.inactive = 0u;
        ControlledEffects active_effects;
        pal4::portable::ObjectMemory manager_memory;
        const auto manager=manager_memory.Allocate(400u);
        manager_memory.WriteDword(manager+384u,0xffffffffu);
        manager_memory.WriteDword(manager+388u,0u);
        pal4::portable::CombatPrepareEventOwner active(
            0x1000u, manager, 0x3000u, state, router, start_subscription, active_effects);
        active.BindManagerStorage(manager_memory);
        Check(manager_memory.ReadDword(manager+304u)==active.Subscription() &&
              manager_memory.ReadDword(manager+308u)==router.Key("combat_prepare"),
              "Combat prepare subscription was not published in the manager image");
        const auto normal_payload = active.Publish(0);
        (void)router.Dispatch("combat_prepare", normal_payload);
        active.Release(normal_payload);
        Check(state.phase == 1u && start_events == 1u &&
              active_effects.creates == 2u && active_effects.releases == 2u &&
              manager_memory.ReadDword(manager+384u)==2u && manager_memory.ReadDword(manager+388u)==42u,
              "active prepare did not wait for its own effect");
        Check(!active.EffectEnded({1u, 42u}, 0u) && !active.EffectEnded({2u, 41u}, 0u) &&
              !active.EffectEnded({2u, 42u}, 1u) && start_events == 1u,
              "unrelated effect started combat");
        manager_memory.WriteDword(manager+384u,3u);
        Check(!active.EffectEnded({2u,42u},0u),"prepare ignored the live manager handle");
        manager_memory.WriteDword(manager+384u,2u);
        Check(active.EffectEnded({2u, 42u}, 0u) && state.phase == 2u &&
              start_events == 2u && received_payload == 0u &&
              !active.EffectEnded({2u, 42u}, 0u),
              "matching effect did not start combat exactly once");
        active.Close();
        Check(manager_memory.ReadDword(manager+304u)==0u && manager_memory.ReadDword(manager+308u)==0u,
              "Combat prepare subscription remained in the manager image");
        if(argc==2 || (argc==3 && std::string_view(argv[2])=="--inventory")) {
            using namespace pal4::portable;
            struct Settings final : ICombatPrepareSettings {
                bool Available() const noexcept override { return true; }
                std::uint32_t ReadWord(std::uint32_t offset) override {
                    Check(offset==492u || offset==476u,"expected retail default effect selection");
                    return 0;
                }
                std::optional<std::string> ResolveEffectName(std::uint32_t) override { return {}; }
            } settings;
            std::ifstream input(argv[1],std::ios::binary);
            PackageReader package(input);
            auto read=[&](std::string_view name)->std::optional<std::vector<std::uint8_t>> {
                if(!package.Find(name)) return {};
                return package.Read(name);
            };
            EffectDocuments documents(read);
            if(argc==3) {
                for(const auto* name:{"CA9","CA10","CA11","CA1","CA2","CA3","CA4","CA5"}) {
                    const auto plan=ReadEffectPlan(*documents.Load(name));
                    std::cout<<name<<" camera_start="<<plan.camera_start<<'\n';
                    for(std::size_t i=0;i<plan.object_ids.size();++i)
                        std::cout<<"  object["<<i<<"] "<<plan.object_ids[i]<<": "
                                 <<plan.templates.at(plan.object_ids[i]).name<<'\n';
                    for(std::size_t i=0;i<plan.task_ids.size();++i)
                        std::cout<<"  task target="<<plan.task_ids[i]<<": "
                                 <<plan.task_parameters[i].name<<'\n';
                }
                return 0;
            }
            EffectTextures textures(read);
            GameplayCrtRandom random;
            ParticleCounts particles;
            EffectObjectCounts objects;
            EffectPlayback playback([&](std::string_view name) {
                std::cout<<"Combat prepare effect: "<<name<<'\n';
                return ReadEffectPlan(*documents.Load(name));
            },textures,random,particles,objects);
            Check(playback.SupportIssue("CA11")=="CameraObject host factory is not bound",
                  "retail camera support check lost the missing host reason");
            CombatPreparePlaybackServices services(0x2000u,playback,random,settings);
            CombatPrepareEventOwner original(0x1000u,0x2000u,0x3000u,state,router,start_subscription,services);
            state.phase=1u;
            services.BindCompletion(original);
            const auto token=original.Publish(0);
            try { (void)router.Dispatch("combat_prepare",token); }
            catch (...) { original.Release(token); services.UnbindCompletion(); throw; }
            original.Release(token);
            Check(state.phase==1u && playback.ActiveCount()==2u,"retail prepare skipped the effect wait");
            for(unsigned i=0;i<600 && state.phase==1u;++i) playback.Advance(1.f/60.f);
            Check(state.phase==2u && start_events==3u,"retail effect did not complete normal preparation");
            services.UnbindCompletion();
            original.Close();
            std::cout<<"retail prepare playback continuation passed\n";
        }
        Check(router.Unsubscribe(start_subscription) &&
              router.SubscriptionCount() == 0u,
              "combat_prepare/combat_start subscriptions were not retired");
        std::cout << "inactive and active combat_prepare shared transition contract passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
