#include "core/combat/handoff.h"
#include "core/combat/combat_property_writer.h"
#include <tinyxml.h>
#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>
#include <vector>

namespace pal4::portable {
struct ChapterCombatHandoff::Impl final : ICombatPropertyWriterRuntime {
    explicit Impl(IChapterCombatHost& h) : host(h) {}
    IChapterCombatHost& host;
    std::unique_ptr<TiXmlElement> document;
    std::vector<std::string> names;
    std::array<std::string, 2> values;
    std::vector<TiXmlElement*> nodes;
    bool dispatching{};
    static constexpr std::array<std::uint32_t, 7> keys{
        0x8fa264u, 0x8fa254u, 0x8fa244u, 0x8fa224u,
        0x8fa214u, 0x8fa200u, 0x8fa1f0u};
    static constexpr std::array<const char*, 7> labels{
        "CombatScene", "CombatArea", "StartType", "CbMonster",
        "MonsterId", "CombatPosition", "MonsterAbState"};
    const char* Label(std::uint32_t key) const {
        for (std::size_t i=0; i<keys.size(); ++i)
            if (keys[i]==key) return labels[i];
        throw std::invalid_argument("unknown combat property key");
    }
    TiXmlElement& Node(std::uint32_t token) {
        if (!document || !token || token>nodes.size())
            throw std::logic_error("invalid combat document node");
        return *nodes[token-1];
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        for (auto key : keys) if (address==key+4u) return key;
        throw std::invalid_argument("unknown combat property record");
    }
    void SetString(std::uint32_t node, std::uint32_t key, std::uint32_t value) override {
        if (!value || value>values.size()) throw std::invalid_argument("invalid combat string token");
        Node(node).SetAttribute(Label(key), values[value-1].c_str());
    }
    std::uint8_t WriteInt(std::uint32_t node, std::uint32_t key, std::uint32_t value) override {
        Node(node).SetAttribute(Label(key), std::bit_cast<std::int32_t>(value));
        return 1;
    }
    std::uint32_t CreateNode(std::uint32_t parent, std::uint32_t name) override {
        auto child=std::make_unique<TiXmlElement>(Label(name));
        auto* raw=child.get();
        nodes.push_back(raw);
        Node(parent).LinkEndChild(child.release());
        return static_cast<std::uint32_t>(nodes.size());
    }
    std::uint32_t CombatSystemInstance() override { return 1; }
    std::uint32_t SetProperty110(std::uint32_t system, std::uint32_t value) override {
        if (system!=1) throw std::logic_error("invalid combat system token");
        host.SetCombatProperty110(value);
        return value;
    }
};

ChapterCombatHandoff::ChapterCombatHandoff(IChapterCombatHost& host) : impl_(std::make_unique<Impl>(host)) {}
ChapterCombatHandoff::~ChapterCombatHandoff() = default;
std::optional<std::int32_t> ChapterCombatHandoff::CurrentStateId() { return impl_->host.CurrentStateId(); }
void ChapterCombatHandoff::CreateDocument(std::string_view root) {
    if (impl_->document || root!="CombatParam") throw std::logic_error("invalid combat document creation");
    auto doc=std::make_unique<TiXmlElement>("CombatParam");
    impl_->nodes.push_back(doc.get());
    impl_->document=std::move(doc);
}
std::string ChapterCombatHandoff::ResolveArenaPath(std::string_view arena) { return impl_->host.ResolveArenaPath(arena); }
void ChapterCombatHandoff::ClearStateNames() { impl_->names.clear(); }
void ChapterCombatHandoff::AddStateName(std::string_view name) {
    // PALGameIV 5B6A40 visits the original insertion order; duplicate
    // additions are discarded by the state collection insertion routine.
    if(std::find(impl_->names.begin(),impl_->names.end(),name)==impl_->names.end())
        impl_->names.emplace_back(name);
}
std::size_t ChapterCombatHandoff::StateNameCount() { return impl_->names.size(); }
void ChapterCombatHandoff::SetCombatWorld(std::string_view node, std::string_view path, std::uint32_t mode, std::int32_t count) {
    if (!impl_->document || impl_->dispatching) throw std::logic_error("combat document is not writable");
    impl_->values={std::string(node),std::string(path)};
    (void)CombatPropertyWriter::SetCombatProperties(1,1,2,mode,std::bit_cast<std::uint32_t>(count),*impl_);
}
void ChapterCombatHandoff::SetCombatMonster(std::uint32_t id, std::uint32_t value, std::uint32_t group) {
    if (!impl_->document || impl_->dispatching) throw std::logic_error("combat document is not writable");
    (void)CombatPropertyWriter::SetMonsterProperties(1,id,value,group,*impl_);
}
void ChapterCombatHandoff::EnterState(std::uint32_t id) {
    if (!impl_->document || impl_->dispatching || id!=3) throw std::logic_error("invalid combat state dispatch");
    impl_->dispatching=true;
    struct Guard { bool& flag; ~Guard(){flag=false;} } guard{impl_->dispatching};
    impl_->host.DispatchCombat(id,*impl_->document);
}
std::int32_t ChapterCombatHandoff::DestroyDocument() noexcept {
    if (impl_->dispatching) return 0;
    impl_->nodes.clear(); impl_->document.reset(); impl_->values={}; return 0;
}
std::span<const std::string> ChapterCombatHandoff::StateNames() const noexcept { return impl_->names; }
bool ChapterCombatHandoff::DocumentOpen() const noexcept { return bool(impl_->document); }
}
