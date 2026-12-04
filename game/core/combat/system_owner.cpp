#include "core/combat/system_owner.h"
#include "core/combat/combat_system_config_init.h"

#include <stdexcept>
#include <utility>

namespace pal4::portable {
ChapterCombatSystemOwner::ChapterCombatSystemOwner() {
    token_ = CombatSystemLifecycle::Create(*this);
}
ChapterCombatSystemOwner::~ChapterCombatSystemOwner() {
    (void)CombatSystemLifecycle::Destroy(token_, *this);
}
std::uint32_t ChapterCombatSystemOwner::Allocate(std::uint32_t bytes) {
    if (bytes != sizeof(image_)) throw std::invalid_argument("Combat System image size");
    return memory_.MapBorrowedBytes(std::as_writable_bytes(std::span{&image_, 1u}));
}
std::uint32_t ChapterCombatSystemOwner::Construct(std::uint32_t object) {
    // 574FD0 and 579770 scalar defaults. Member construction is owned elsewhere.
    memory_.WriteDword(object + 448u, 1u);
    memory_.WriteByte(object + 500u, 1u);
    image_.frame.result = 3u;
    image_.frame.phase = 7u;
    return object;
}
void ChapterCombatSystemOwner::Destruct(std::uint32_t) {}
std::uint32_t ChapterCombatSystemOwner::Free(std::uint32_t object) { memory_.UnmapBorrowed(object); return 1u; }
void ChapterCombatSystemOwner::CheckAddress(std::uint32_t address, std::uint32_t size) const {
    if (address < token_ || address - token_ > CombatSystemLifecycle::kObjectBytes - size)
        throw std::invalid_argument("foreign Combat System address");
}
std::uint32_t ChapterCombatSystemOwner::ReadWord(std::uint32_t address) {
    CheckAddress(address, 4u);
    return memory_.ReadDword(address);
}
std::uint8_t ChapterCombatSystemOwner::ReadByte(std::uint32_t address) {
    CheckAddress(address, 1u);
    return memory_.ReadByte(address);
}
void ChapterCombatSystemOwner::WriteWord(std::uint32_t address, std::uint32_t value) {
    CheckAddress(address, 4u);
    memory_.WriteDword(address, value);
}
void ChapterCombatSystemOwner::WriteByte(std::uint32_t address, std::uint8_t value) {
    CheckAddress(address, 1u);
    memory_.WriteByte(address, value);
}
void ChapterCombatSystemOwner::InitializeRequest(std::uint32_t mode) {
    CombatSystemStart::InitializeRequestFields(token_, mode, *this);
}
void ChapterCombatSystemOwner::ResetConfigurationTail() {
    class Runtime final : public ICombatSystemConfigInitRuntime {
        ChapterCombatSystemOwner& owner;
        std::array<CombatConfigText,3>& texts;
        std::uint32_t base;
        std::size_t Index(std::uint32_t record) const {
            if(record<base+20u || record>base+52u || (record-base-20u)%16u)
                throw std::invalid_argument("foreign Combat tail text");
            return (record-base-20u)/16u;
        }
    public:
        Runtime(ChapterCombatSystemOwner& s,std::array<CombatConfigText,3>& t)
            :owner(s),texts(t),base(s.Token()+432u){}
        std::uint32_t ReadWord(std::uint32_t address) override{return owner.ReadWord(address);}
        void WriteWord(std::uint32_t address,std::uint32_t value) override{owner.WriteWord(address,value);}
        std::uint8_t ReadByte(std::uint32_t address) override{return owner.ReadByte(address);}
        void WriteByte(std::uint32_t address,std::uint8_t value) override{owner.WriteByte(address,value);}
        std::uint32_t StringLength(std::uint32_t address) override{
            if(address!=CombatSystemConfigInit::kErrorString)throw std::invalid_argument("foreign Combat tail literal");
            return 0u;
        }
        bool AllocateText(std::uint32_t record,std::uint32_t length,std::uint8_t mode) override{
            if(length || mode!=1u)throw std::invalid_argument("invalid Combat tail allocation");
            texts[Index(record)]={};return false;
        }
        std::uint8_t AssignErrorText(std::uint32_t record,std::uint32_t length) override{
            if(length)throw std::invalid_argument("invalid Combat tail empty text");
            texts[Index(record)]={};return 0u;
        }
        void ReallocateText(std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected Combat tail allocation");}
        void CopyBytes(std::uint32_t,std::uint32_t,std::uint32_t) override{throw std::logic_error("unexpected Combat tail copy");}
        std::uint8_t SetErrorFlag(std::uint32_t,std::uint8_t) override{throw std::logic_error("unexpected Combat tail text flag");}
        [[noreturn]] void ThrowLength() override{throw std::length_error("Combat tail text length");}
    } runtime(*this,texts_);
    (void)CombatSystemConfigInit::InitializeStrings(token_+432u,runtime);
}
CombatConfigText ChapterCombatSystemOwner::ReadTextProperty(std::uint32_t address) {
    if (address < token_ + 452u || address >= token_ + 500u || (address - token_ - 452u) % 16u)
        throw std::invalid_argument("foreign Combat configuration text");
    return texts_[(address - token_ - 452u) / 16u];
}
void ChapterCombatSystemOwner::ApplyConfiguration(const CombatConfigSnapshot& value) {
    auto texts = value.texts;
    for (std::uint32_t i = 0; i != 5u; ++i) memory_.WriteDword(token_ + 432u + i * 4u, value.words[i]);
    for (std::uint32_t i = 0; i != 3u; ++i) memory_.WriteByte(token_ + 500u + i, value.flags[i]);
    texts_.swap(texts);
}
std::uint32_t ChapterCombatSystemOwner::ReleaseText(CombatConfigText& text, std::uint32_t) noexcept {
    text.value.clear(); return 0u;
}
void ChapterCombatSystemOwner::SetText(CombatConfigTextSlot slot, std::string_view value) {
    const auto index = static_cast<std::size_t>(slot);
    if (index >= texts_.size()) throw std::invalid_argument("Combat text slot");
    std::string copy(value); texts_[index].value.swap(copy);
}
CombatConfigSnapshot ChapterCombatSystemOwner::Snapshot() const {
    CombatConfigSnapshot result;
    auto& memory = const_cast<ObjectMemory&>(memory_);
    for (std::uint32_t i = 0; i != 5u; ++i) result.words[i] = memory.ReadDword(token_ + 432u + i * 4u);
    for (std::uint32_t i = 0; i != 3u; ++i) result.flags[i] = memory_.ReadByte(token_ + 500u + i);
    result.texts = texts_; return result;
}
} // namespace pal4::portable
