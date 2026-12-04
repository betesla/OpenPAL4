#pragma once

#include "core/combat/combat_system_start.h"
#include "core/combat/combat_system_start_ready.h"
#include "core/combat/combat_system_update.h"

#include <array>
#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace pal4 {
class NativeScriptEventRouter;
}

namespace pal4::portable {
class CombatStartOwner;

// The selected platform callback owner must install a real event/input path.
class ICombatStartInputCallback {
public:
    virtual ~ICombatStartInputCallback() = default;
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    virtual void Install() = 0;
    [[nodiscard]] virtual bool Installed() const noexcept = 0;
};

// A real spatial listener must be selected and live before Start reaches its
// ready tail. Merely storing a CameraFollow vector is not a listener.
class ICombatStartSpatialListener {
public:
    virtual ~ICombatStartSpatialListener() = default;
    [[nodiscard]] virtual bool Available() const noexcept = 0;
    virtual void SetPosition(const std::array<float, 3>& position) = 0;
};

// Owns synchronous, logical payloads for the portable mode-1
// ActorManagerCombatPrepare consumer. Publish returns a host-safe token, never
// an address. The actual router subscriber resolves it through this owner.
class ICombatPreparePayloadOwner {
public:
    virtual ~ICombatPreparePayloadOwner() = default;
    [[nodiscard]] virtual pal4::NativeScriptEventRouter& Router() noexcept = 0;
    [[nodiscard]] virtual std::uint32_t Subscription() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t Publish(std::int32_t start_type) = 0;
    virtual void Release(std::uint32_t token) = 0;
};

// Wraps the existing platform Start services. Bind the actual CombatStartOwner
// immediately after constructing it with this wrapper as its platform. The
// wrapper owns no Combat models, callbacks, router consumers, or audio devices.
class CombatStartReadyOwner final : public pal4::ICombatSystemStartServices,
                                   public pal4::ICombatSystemStartReadyRuntime {
public:
    CombatStartReadyOwner(pal4::ICombatSystemStartServices& platform,
        CombatSystemFrameState&, pal4::NativeScriptEventRouter&,
        ICombatStartInputCallback&, ICombatPreparePayloadOwner&,
        ICombatStartSpatialListener&);
    ~CombatStartReadyOwner() override;
    CombatStartReadyOwner(const CombatStartReadyOwner&) = delete;
    CombatStartReadyOwner& operator=(const CombatStartReadyOwner&) = delete;

    void BindStartOwner(CombatStartOwner&);
    void BindStagedRoster(std::function<void()> prepare,std::function<void()> rollback);
    void UnbindStagedRoster();

    void InitializeRequest(std::uint32_t) override;
    std::int32_t ConfigChildCount(std::uint32_t) override;
    std::optional<std::string> FindAttributeString(
        std::uint32_t, std::string_view) override;
    std::int32_t GetConfigInt(std::uint32_t, std::string_view,
                              std::int32_t) override;
    bool ColdInitialized() override;
    void InitializeCold() override;
    void ResetCollections() override;
    void ClearRosters() override;
    void ResetConsole() override;
    bool Inactive() override;
    void LoadWorld(std::string_view, std::string_view) override;
    void InitializeGameManager() override;
    void ShowUi() override;
    void CreateMonsters(std::uint32_t, std::int32_t) override;
    void CreatePlayers() override;
    bool HasPlayers() override;
    bool CommitReady(std::int32_t start_type) override;

    // ICombatSystemStartReadyRuntime, invoked by the shared Commit algorithm.
    void InstallInputCallback() override;
    void PublishStateOne() override;
    void DispatchPrepare(std::int32_t start_type) override;
    void ResetAudioPosition() override;

private:
    void ValidateReadyBindings() const;

    pal4::ICombatSystemStartServices& platform_;
    CombatSystemFrameState& frame_state_;
    pal4::NativeScriptEventRouter& router_;
    ICombatStartInputCallback& input_;
    ICombatPreparePayloadOwner& prepare_payload_;
    ICombatStartSpatialListener& listener_;
    CombatStartOwner* start_{};
    std::function<void()> prepare_roster_,rollback_roster_;
};
} // namespace pal4::portable
