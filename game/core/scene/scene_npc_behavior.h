#pragma once

#include "core/characters/behavior_helper_configuration.h"
#include "core/characters/monster_behavior_scheduler.h"
#include "core/characters/monster_behavior_tasks.h"
#include "core/characters/monster_movement.h"
#include "core/characters/monster_path_save.h"
#include "core/characters/monster_path_restore.h"
#include "core/objects/game_object_orientation_updater.h"
#include "core/scene/scene_movement.h"

#include <bit>
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::portable::detail {

class SceneNpcBehaviorGrid {
public:
    using Identifier = std::function<std::uint32_t()>;
    SceneNpcBehaviorGrid(std::span<const ScenePath> paths, std::span<const CollisionTriangle> floor,
                         MonsterMovementWorld::Random random, Identifier identifier,
                         std::span<GameObjectOrientationGlobals,2> orientation)
        : paths_(std::make_shared<ScenePathways>(generation, paths)),
          world(generation, paths_, std::move(random)), movement_(world), floor(floor),
          orientation(orientation), identifier(std::move(identifier)) {}
    void Advance(float seconds) {
        world.UpdateMembers(seconds, [this](auto helper, float elapsed) {
            const auto obstacles = world.SecondaryObstacles(helper);
            (void)movement_.Update(helper, obstacles, elapsed);
        });
    }
    static constexpr std::uint64_t generation = 1;
private:
    std::shared_ptr<ScenePathways> paths_;
public:
    MonsterMovementWorld world;
private:
    MonsterMovement movement_;
public:
    SceneMovement floor;
    std::span<GameObjectOrientationGlobals,2> orientation;
    Identifier identifier;
};

// One source group, event processor and original action queue per live actor.
// The group belongs to the arena and outlives this owner.
class SceneNpcBehavior final : private IMonsterBehaviorActionFactory {
public:
    using Transform = std::function<MonsterTransformRows()>;
    using Orient = std::function<void(const BehaviorVector3&, const BehaviorVector3&)>;
    static bool SupportsKind(std::int32_t kind) { return kind == 0 || kind == 2 || kind == 3; }
    SceneNpcBehavior(SceneNpcBehaviorGrid& grid, std::uint32_t index, const BinaryXmlNode& group,
                     MonsterBehaviorDefinition definition, ActorPlayback& animation, float radius,
                     Transform transform, Orient orient)
        : grid_(grid), index_(index), group_(group), definition_(std::move(definition)),
          animation_(animation), radius_(radius), transform_(std::move(transform)), orient_(std::move(orient)),
          tasks_(*this, [this] { return grid_.world.Rand(); }) {
        Resume();
    }
    ~SceneNpcBehavior() override {
        try { tasks_.Cancel(); } catch (...) {}
    }
    void Pause() {
        scheduler_.reset();
        tasks_.Cancel();
        CheckFailure();
    }
    void Resume() {
        Pause();
        scheduler_ = std::make_unique<MonsterBehaviorScheduler>(
            definition_, MonsterSchedulerBindings{
                [this] { return tasks_.Ready(); },
                [this] { return tasks_.Start(definition_); },
                [this](float elapsed) { return tasks_.Advance(elapsed); },
                [this] { return grid_.world.Rand(); }
            }, memory_);
        // GameObjectBehaviorSetup (0x439470/0x4394f0) enables each new
        // processor after binding the condition, including on script resume.
        scheduler_->SetEnabled(true);
    }
    void Advance(float seconds) {
        if (scheduler_) (void)scheduler_->Advance(seconds);
        CheckFailure();
    }
private:
    void CheckFailure() {
        if (failure_) std::rethrow_exception(failure_);
    }
    class Orientation final : public IGameObjectOrientationRuntime {
    public:
        Orientation(SceneNpcBehavior& owner, BehaviorPathEndpointState& helper)
            : owner_(owner), helper_(helper) {}
        double GetDoubleProperty(std::uint32_t) override { return double(owner_.radius_) * 2.0; }
        float ReadSubjectVectorComponent(std::uint32_t, std::uint32_t slot, std::uint32_t component) override {
            return BehaviorHelperConfiguration::ReadVector(helper_, slot).at(component);
        }
        void InitializeMovementAdapter() override { (void)owner_.grid_.floor.ActiveChild(); }
        void CheckObjectIntersection(BehaviorVector3& candidate, float above, float below,
                                     std::uint32_t, std::uint32_t) override {
            (void)owner_.grid_.floor.CheckPrimaryAndAdjust(candidate, above, below);
        }
        void UpdateSubjectPosition(std::uint32_t, const BehaviorVector3& candidate) override {
            BehaviorHelperConfiguration::SetVector(helper_, 0x1c, candidate);
        }
        void UpdateOrientation(std::uint32_t, const BehaviorVector3& direction,
                               const BehaviorVector3&, const BehaviorVector3&,
                               const BehaviorVector3& candidate) override {
            owner_.orient_(direction, candidate);
        }
    private:
        SceneNpcBehavior& owner_;
        BehaviorPathEndpointState& helper_;
    };
    class Action final : public IMonsterBehaviorAction {
    public:
        Action(SceneNpcBehavior& owner, std::int32_t kind)
            : owner_(owner), kind_(kind) {
            const SceneMonsterHandle actor{SceneNpcBehaviorGrid::generation, owner.index_};
            const auto id = owner.grid_.identifier();
            auto& world = owner.grid_.world;
            switch (kind_) {
            case 2: helper_ = world.CreateAnimation(actor, id); break;
            case 3: helper_ = world.CreateRandom(actor, id); break;
            default: helper_ = world.CreateEndpoint(actor, id); break;
            }
        }
        ~Action() override { Release(); }
        void Enter() override {
            if (!RestoreNpcPath(kind_, Image(), owner_.group_, owner_.memory_, owner_.transform_(),
                                owner_.radius_, owner_.animation_, owner_.grid_.world))
                throw std::runtime_error("NPC behavior did not register a helper");
            // The original restore overwrites C02 speed with zero on a cold
            // start. Only prime a resolved patrol when its wait has ended.
            auto& state = Image();
            if (kind_ == 0 && state.words[47] && std::bit_cast<float>(state.words[25]) == 0.f) {
                const auto walkSpeed = std::bit_cast<float>(state.words[27]);
                if (walkSpeed > 0.f)
                    BehaviorHelperConfiguration::SetScalar(state, 0x68, walkSpeed);
            }
        }
        bool Active() const override { return (Image().words[0xb8 / 4] & 0xffu) != 0; }
        void SetActive(bool active) override {
            auto& state = Image().words[0xb8 / 4];
            state = (state & ~0xffu) | (active ? 1u : 0u);
        }
        void Update(float) override {
            if (kind_ == 2) return;
            auto& helper = Image();
            GameObjectOrientationSubjectState subject{};
            subject.bytes[0xb9] = static_cast<std::uint8_t>(helper.words[0xb8 / 4] >> 8u);
            GameObjectState target{};
            Orientation runtime(owner_, helper);
            if (kind_ == 3) {
                target.words[0x0c / 4] = 1u;
                GameObjectOrientationUpdater::UpdateVtable5(
                    target, subject, helper_.token, owner_.grid_.orientation[1], runtime);
            } else {
                target.words[0x24 / 4] = 1u;
                GameObjectOrientationUpdater::UpdateVtable3(
                    target, subject, helper_.token, owner_.grid_.orientation[0], runtime);
            }
        }
        bool Complete() const override {
            if (kind_ == 2) return owner_.animation_.Completed();
            throw std::logic_error("NPC movement completion is determined by the task duration");
        }
        void Release() noexcept override {
            if (!helper_.token) return;
            auto& world = owner_.grid_.world;
            try {
                if (world.Registered(helper_)) (void)SaveNpcPath(kind_, helper_, owner_.memory_, owner_.animation_, world);
                else world.DestroyHelper(helper_);
            } catch (...) {
                owner_.failure_ = std::current_exception();
                try { if (world.Contains(helper_)) world.DestroyHelper(helper_); } catch (...) {}
            }
            helper_ = {};
        }
    private:
        BehaviorPathEndpointState& Image() const { return owner_.grid_.world.Helper(helper_); }
        SceneNpcBehavior& owner_;
        std::int32_t kind_;
        MonsterHelperHandle helper_;
    };
    bool Supports(std::int32_t kind) const override { return SupportsKind(kind); }
    std::unique_ptr<IMonsterBehaviorAction> Create(std::int32_t kind) override {
        if (!Supports(kind)) throw std::logic_error("NPC behavior action class is unbound");
        return std::make_unique<Action>(*this, kind);
    }
    SceneNpcBehaviorGrid& grid_;
    std::uint32_t index_;
    const BinaryXmlNode& group_;
    MonsterBehaviorDefinition definition_;
    ActorPlayback& animation_;
    float radius_;
    Transform transform_;
    Orient orient_;
    BinaryXmlNode memory_;
    std::exception_ptr failure_;
    MonsterBehaviorTasks tasks_;
    std::unique_ptr<MonsterBehaviorScheduler> scheduler_;
};

}  // namespace pal4::portable::detail
