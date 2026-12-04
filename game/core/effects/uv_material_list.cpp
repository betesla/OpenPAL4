#include "core/effects/uv_material_list.h"
#include "core/compat/rw_dict_schema.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace pal4::portable {
namespace {
void Require(bool value, const char* message) {
    if (!value) throw std::logic_error(message);
}
// Bounded handles address the actual source material table and owned list.
// Stream/Clump traversal belongs to the resource loader, not this list adapter.
class MaterialList final : public IRwDictSchemaRuntime {
public:
    explicit MaterialList(const UvMaterialBindings& source) : source_(source) {
        Require(source.materials.size() <= 65536, "UV material list exceeds budget");
    }
    std::vector<std::uint32_t> Build() {
        const auto list = CreateList(4, 0);
        for (auto id : source_.traversal) {
            Require(id < source_.materials.size(), "UV traversal material absent");
            (void)RwDictSchema::AddUVAnimToList(id + 1, list, *this);
        }
        auto result = std::move(materials_);
        for (auto& id : result) --id;
        return result;
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        return materials_.at(Index(address));
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        materials_.at(Index(address)) = value;
    }
    std::uint32_t ListBegin(std::uint32_t list) override { CheckList(list); return 4; }
    std::uint32_t ListEnd(std::uint32_t list) override {
        CheckList(list); return 4 + 4 * static_cast<std::uint32_t>(materials_.size());
    }
    std::uint32_t ListAppend(std::uint32_t list) override {
        CheckList(list);
        Require(materials_.size() < source_.materials.size(), "UV list append exceeds source");
        materials_.push_back(0);
        return 4 * static_cast<std::uint32_t>(materials_.size());
    }
    bool HasUVAnim(std::uint32_t material) override {
        Require(material && material <= source_.materials.size(), "UV material handle absent");
        const auto& names = source_.materials[material - 1];
        return std::any_of(names.begin(), names.end(), [](const auto& name) { return !name.empty(); });
    }
    std::uint32_t CreateList(std::uint32_t size, std::uint32_t hint) override {
        Require(size == 4 && hint == 0 && !created_, "invalid UV list creation");
        created_ = true; return 1;
    }
    void DestroyList(std::uint32_t) override { Unexpected(); }
    void DestroyDict(std::uint32_t) override { Unexpected(); }
    std::uint32_t SetCurrentDict(std::uint32_t) override { Unexpected(); }
    std::uint32_t OpenStream(std::uint32_t, std::uint32_t, const char*) override { Unexpected(); }
    bool FindChunk(std::uint32_t, std::uint32_t) override { Unexpected(); }
    std::uint32_t ReadDict(std::uint32_t) override { Unexpected(); }
    void CloseStream(std::uint32_t) override { Unexpected(); }
    using Callback = std::uint32_t (*)(std::uint32_t, std::uint32_t, IRwDictSchemaRuntime&);
    std::uint32_t ForAllAtomics(std::uint32_t, Callback, std::uint32_t) override { Unexpected(); }
    std::uint32_t ForAllWorldMaterials(std::uint32_t, Callback, std::uint32_t) override { Unexpected(); }
    std::uint32_t ForAllGeometryMaterials(std::uint32_t, Callback, std::uint32_t) override { Unexpected(); }
    void AdvanceUVAnim(std::uint32_t, float) override { Unexpected(); }
    void ApplyUVAnim(std::uint32_t) override { Unexpected(); }
private:
    [[noreturn]] static void Unexpected() { throw std::logic_error("operation outside UV material list adapter"); }
    void CheckList(std::uint32_t list) const { Require(created_ && list == 1, "foreign UV material list"); }
    std::size_t Index(std::uint32_t address) const {
        Require(address >= 4 && address % 4 == 0, "unaligned UV list address");
        return address / 4 - 1;
    }
    const UvMaterialBindings& source_;
    std::vector<std::uint32_t> materials_;
    bool created_{};
};
}
std::vector<std::uint32_t> BuildUvMaterialList(const UvMaterialBindings& bindings) {
    return MaterialList(bindings).Build();
}
}
