#pragma once
#include "core/combat/combat_model_binding.h"
#include "core/combat/combat_stage_entry.h"
#include <functional>
#include <string>
#include <vector>

namespace pal4::portable {
class CombatRoster;
// Actual camera/shadow/hand activation must be supplied by their owning host.
// Scene membership alone is not an implementation of native 52ADF0/52AE70.
class ICombatWorldModelServices {
public:
    virtual ~ICombatWorldModelServices()=default;
    virtual void Activate(const CombatBoundModelView&,const Scene&)=0;
    virtual void Deactivate(const CombatBoundModelView&,const Scene&)=0;
};
struct CombatWorldEnvironment {std::string kind;Scene mesh;};
class CombatWorldScene final : public ICombatStageServices,private ICombatModelScene {
public:
    CombatWorldScene(std::shared_ptr<ArenaSource>,std::string scene,CombatActorRegistry&,
                     pal4::NativeScriptEventRouter&,ICombatWorldModelServices&);
    // Uses the CombatRuntimeOwner's already-loaded area BSP. The referenced
    // Scene must remain alive until Close/destruction; CombatWorld lease
    // release is ordered after this owner by ICombatStartSessionLifecycle.
    CombatWorldScene(std::shared_ptr<ArenaSource>,std::string scene,
                     const Scene& leased_world,CombatActorRegistry&,
                     pal4::NativeScriptEventRouter&,ICombatWorldModelServices&);
    ~CombatWorldScene();
    CombatWorldScene(const CombatWorldScene&)=delete;
    CombatWorldScene& operator=(const CombatWorldScene&)=delete;
    [[nodiscard]] const Scene& World() const noexcept;
    [[nodiscard]] ArenaSource& Source() const;
    [[nodiscard]] std::string_view Area() const noexcept;
    [[nodiscard]] const std::vector<CombatWorldEnvironment>& Environment() const noexcept;
    [[nodiscard]] std::size_t ModelCount() const noexcept;
    [[nodiscard]] std::uint32_t SceneJoinSubscription() const override;
    [[nodiscard]] std::uint32_t PlayerSceneJoinSubscription() const override;
    // The renderer borrows each live binding for this call only. Render-time
    // events, detach/refresh and close are rejected, rather than invalidating it.
    void VisitModels(const std::function<void(const CombatBoundModelView&)>&);
    void BindRoster(const CombatRoster&);
    void VisitRosterModels(const std::function<void(ICombatSceneModel&,const CombatBoundModelView&)>&);
    void Close();
private:
    void Activate(ICombatSceneModel&) override;
    void Deactivate(ICombatSceneModel&) override;
    bool Contains(const ICombatSceneModel&) const noexcept override;
    void RequireMutation(const ICombatSceneModel&) const override;
    void Handle(std::size_t,std::uint32_t);
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
