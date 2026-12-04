#include "core/characters/actor_control_save_restore.h"

#include "core/resources/binary_xml_config.h"

#include <optional>
#include <stdexcept>

namespace pal4::portable {
namespace {

class DocumentRuntime final : public pal4::IActorControlConfigInitRuntime {
public:
    explicit DocumentRuntime(const pal4::BinaryXmlNode& document)
        : document_(document) {}

    void InitializeDocument(pal4::ActorControlXmlConfigDocument& document,
                           std::string_view root, std::uint32_t flag) override {
        Require(!active_ && root == "Actor-Controller" && flag == 0u &&
                    document_.name == root,
                "saved Actor-Controller document/root mismatch");
        active_ = true;
        document.words.fill(0u);
    }
    void InitializeFacet(pal4::ActorControlXmlWriteFacet& facet,
                         std::uint32_t argument) override {
        Require(active_ && argument == 1u,
                "saved Actor-Controller load facet mismatch");
        facet.ResetVtable();
    }
    bool CheckVersionAndType(pal4::ActorControlXmlWriteFacet&,
                             pal4::ActorControlXmlConfigDocument&) override {
        return active_;
    }
    std::uint32_t FindAttribute(pal4::ActorControlXmlConfigDocument&,
                                std::string_view name) override {
        Require(active_, "saved Actor-Controller document is inactive");
        if (name != "m_isNeedBlendTailAngle")
            throw std::out_of_range("unsupported Actor-Controller save field");
        if (document_.FindAttribute(name) == nullptr) return 0u;
        return 1u;
    }
    std::uint32_t AttributeToInt(std::uint32_t attribute,
                                 const std::uint32_t* fallback) override {
        Require(active_ && attribute == 1u && fallback,
                "saved Actor-Controller attribute token mismatch");
        return document_.FindAttribute("m_isNeedBlendTailAngle")
            ->ToInt(*fallback);
    }
    void ResetFacetVtable(pal4::ActorControlXmlWriteFacet& facet) override {
        facet.ResetVtable();
    }
    void DestroyDocument(pal4::ActorControlXmlConfigDocument&) override {
        Require(active_, "saved Actor-Controller document cleanup mismatch");
        active_ = false;
    }

private:
    static void Require(bool value, const char* message) {
        if (!value) throw std::logic_error(message);
    }
    const pal4::BinaryXmlNode& document_;
    bool active_{};
};

class Runtime final : public IActorControlSaveRestoreRuntime {
public:
    Runtime(const pal4::BinaryXmlNode& document,
            IActorControlSaveRestoreRuntime& services)
        : document_(document), services_(services) {}

    void InitializeDocument(pal4::ActorControlXmlConfigDocument& d,
                            std::string_view root, std::uint32_t flag) override {
        document_.InitializeDocument(d, root, flag);
    }
    void InitializeFacet(pal4::ActorControlXmlWriteFacet& f,
                         std::uint32_t argument) override {
        document_.InitializeFacet(f, argument);
    }
    bool CheckVersionAndType(pal4::ActorControlXmlWriteFacet& f,
                             pal4::ActorControlXmlConfigDocument& d) override {
        return document_.CheckVersionAndType(f, d);
    }
    std::uint32_t FindAttribute(pal4::ActorControlXmlConfigDocument& d,
                                std::string_view name) override {
        return document_.FindAttribute(d, name);
    }
    std::uint32_t AttributeToInt(std::uint32_t a,
                                 const std::uint32_t* fallback) override {
        return document_.AttributeToInt(a, fallback);
    }
    void ResetFacetVtable(pal4::ActorControlXmlWriteFacet& f) override {
        document_.ResetFacetVtable(f);
    }
    void DestroyDocument(pal4::ActorControlXmlConfigDocument& d) override {
        document_.DestroyDocument(d);
    }

    std::uint32_t ReadWord(std::uint32_t a) override { return services_.ReadWord(a); }
    std::uint32_t MinimapManager() override { return services_.MinimapManager(); }
    void AddIcon(std::uint32_t m, std::string_view n, std::uint32_t i,
                 std::string_view t, std::uint32_t a,
                 std::uint32_t b) override { services_.AddIcon(m,n,i,t,a,b); }
    void SetActiveIcon(std::uint32_t m, std::string_view n,
                       std::uint32_t i) override { services_.SetActiveIcon(m,n,i); }
    void UpdateGrid(std::uint32_t m, std::uint32_t p,
                    std::uint32_t g) override { services_.UpdateGrid(m,p,g); }
    long double ActorScale(std::uint32_t a) override { return services_.ActorScale(a); }
    std::uint32_t MovementAdapter() override { return services_.MovementAdapter(); }
    void UpdateMovement(std::uint32_t a, std::uint32_t p, float l, float h,
                        std::uint32_t f) override { services_.UpdateMovement(a,p,l,h,f); }
    std::uint32_t FloorAttributeManager() override { return services_.FloorAttributeManager(); }
    void UpdateFloorAttributes(std::uint32_t m) override { services_.UpdateFloorAttributes(m); }
    std::uint32_t CameraSubsystem() override { return services_.CameraSubsystem(); }
    std::uint32_t ActiveCamera(std::uint32_t c) override { return services_.ActiveCamera(c); }
    pal4::ActorControlAudioPoint ReadPoint(std::uint32_t a) override { return services_.ReadPoint(a); }
    std::uint32_t AudioManager() override { return services_.AudioManager(); }
    std::uint32_t AudioDriver(std::uint32_t m) override { return services_.AudioDriver(m); }
    void SetAudioPosition(std::uint32_t d,const pal4::ActorControlAudioPoint& p) override { services_.SetAudioPosition(d,p); }
    void SetAudioOrientation(std::uint32_t d,const pal4::ActorControlAudioPoint& f,const pal4::ActorControlAudioPoint& u) override { services_.SetAudioOrientation(d,f,u); }
    void ProcessInput(pal4::PalActorControlState& s) override { services_.ProcessInput(s); }
    void ProcessInputAndClearVector(pal4::PalActorControlState& s) override { services_.ProcessInputAndClearVector(s); }
    std::uint32_t ControllerAccess() override { return services_.ControllerAccess(); }
    void ResetAndSync(std::uint32_t a,std::uint32_t f) override { services_.ResetAndSync(a,f); }

private:
    DocumentRuntime document_;
    IActorControlSaveRestoreRuntime& services_;
};

}  // namespace

std::uint8_t RestoreActorControlSaveConfig(
    pal4::PalActorControlState& control,
    const pal4::BinaryXmlNode& document,
    IActorControlSaveRestoreRuntime& services) {
    if (document.name != "Actor-Controller")
        throw std::invalid_argument("saved Actor-Controller root mismatch");
    Runtime runtime(document, services);
    return pal4::PalActorControlConfigInitializer::Initialize(
        control, 1u, runtime);
}

}  // namespace pal4::portable
