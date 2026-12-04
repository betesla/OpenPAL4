#include "core/session/pet_owner.h"

#include "core/effects/pet_manager.h"
#include "core/characters/borrowed_actor_base_members.h"
#include "core/objects/object_memory.h"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace pal4::portable {
struct ChapterPetOwner::Impl final : PetManagerRuntimeStub {
    ObjectMemory memory;
    std::array<std::uint32_t, PetManager::kObjectBytes/4> image{};
    BaseObjectState base{};
    std::uint32_t token{};
    BorrowedActorBaseMembers members;
    bool live{}, rendering{};

    Impl() : members(memory, [this](BaseObjectState& value) {
        if (&value != &base) throw std::invalid_argument("foreign pet base object");
        return token;
    }) {
        token = memory.MapBorrowed(image);
        try { (void)PetManager::Construct(token, *this); live = true; }
        catch (...) { memory.UnmapBorrowed(token); throw; }
    }
    ~Impl() override {
        if (live) { try { Close(); } catch (...) { std::terminate(); } }
    }
    void BaseConstruct(std::uint32_t object) override {
        Require(object);
        (void)members.Construct(base, token);
        std::copy(base.words.begin(), base.words.end(), image.begin());
    }
    void BaseDestroy(std::uint32_t object) override {
        Require(object);
        std::copy_n(image.begin(), base.words.size(), base.words.begin());
        members.Destroy(base);
    }
    std::uint32_t ReadDword(std::uint32_t address) override { return memory.ReadDword(address); }
    void WriteDword(std::uint32_t address, std::uint32_t value) override { memory.WriteDword(address, value); }
    std::uint32_t UpdateGameObject(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("active chapter pet renderer is unavailable");
    }
    double GetDoubleProperty(std::uint32_t) override {
        throw std::logic_error("stored chapter pet source is unavailable");
    }
    void Require(std::uint32_t object) const {
        if (!token || object != token) throw std::invalid_argument("foreign chapter pet owner");
    }
    void RequireLive() const { if (!live) throw std::logic_error("chapter pet owner is retired"); }
    void Close() {
        if (!live) return;
        if (rendering || image[0x654/4] || image[0x1f0/4])
            throw std::logic_error("chapter pet must retire its live scene before destruction");
        PetManager::Destroy(token, *this);
        memory.UnmapBorrowed(token);
        token = 0; live = false;
    }
};
ChapterPetOwner::ChapterPetOwner() : impl_(std::make_unique<Impl>()) {}
ChapterPetOwner::~ChapterPetOwner() = default;
std::uint32_t ChapterPetOwner::Identity() const { impl_->RequireLive(); return impl_->token; }
bool ChapterPetOwner::Enabled() const { impl_->RequireLive(); return impl_->image[0x654/4] != 0; }
void ChapterPetOwner::InitializeStoredData() {
    impl_->RequireLive();
    if (impl_->rendering) throw std::logic_error("pet frame is active");
    (void)PetManager::InitializeStoredPetData(impl_->token, *impl_);
}
void ChapterPetOwner::Render(std::uint32_t camera) {
    impl_->RequireLive();
    if (!camera || impl_->rendering) throw std::logic_error("invalid or reentrant pet frame");
    struct Guard { bool& active; explicit Guard(bool& v):active(v){active=true;} ~Guard(){active=false;} } guard(impl_->rendering);
    (void)PetManager::ConditionalUpdate(impl_->token, camera, *impl_);
}
void ChapterPetOwner::Close() { impl_->Close(); }
} // namespace pal4::portable
