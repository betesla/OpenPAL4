#include "core/combat/combat_skill_system_owner.h"
#include "core/combat/combat_skill_execution_router.h"

#include "core/combat/combat_event_log_entry.h"
#include "core/combat/combat_event_property.h"
#include "core/combat/combat_event_registry_initializer.h"
#include "core/combat/combat_event_data_registry.h"
#include "core/characters/native_player_basic_field_schema.h"
#include "core/characters/native_player_field_schema.h"
#include "core/objects/object_memory.h"
#include "core/base/random_number_generator.h"
#include "core/combat/skill_data_lookup.h"
#include "core/combat/skill_parameter_text_registry.h"
#include "core/combat/skill_property_registry.h"
#include "core/combat/skill_system_dispatch.h"
#include "core/combat/skill_system_event_registry.h"
#include "core/combat/skill_system_lifecycle.h"
#include "core/session/singleton_manager.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <ctime>
#include <exception>
#include <fstream>
#include <limits>
#include <map>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::portable {
namespace {
constexpr std::uint32_t kEventImageBegin = 0x8fa3d8u;
constexpr std::uint32_t kEventImageEnd = 0x8faa10u;
constexpr std::size_t kEventImageWords = (kEventImageEnd - kEventImageBegin) / 4u;
constexpr std::uint32_t kGameCollection = 1u;
constexpr std::uint32_t kBindingCollection = 2u;

struct SkillField final {
    std::string name;
    std::uint32_t offset{};
    std::uint32_t type{};
};

class SkillSchema final : public ISkillPropertyRegistryRuntime,
                          public ISkillParameterTextRuntime {
public:
    void InitializeCollection(std::uint32_t) override {}
    int RegisterCleanup(std::uint32_t) override { return 0; }
    void BeginTemporaryText() override {}
    void ReleaseTemporaryText() override {}
    void AddNamedProperty(SkillPropertyKind kind, std::string_view name,
                          std::uint32_t offset) override {
        fields.push_back({std::string(name), offset,
                          kind == SkillPropertyKind::Effect ? 2u : 1u});
    }
    void AddParameterProperty(std::uint32_t address,
                              std::uint32_t offset) override {
        fields.push_back({texts.at(address), offset, 3u});
    }
    void Sort(std::uint32_t) override {
        std::sort(fields.begin(), fields.end(), [](const auto& lhs, const auto& rhs) {
            return lhs.name < rhs.name;
        });
    }
    void CleanupCollection(std::uint32_t) override { fields.clear(); }
    std::uint8_t ProcessEvent(std::uint32_t, std::uint32_t) override {
        throw std::logic_error("portable Skill schema is not a callback runtime");
    }
    void InitializeText(std::uint32_t address) override { texts[address].clear(); }
    bool CopyLiteral(std::uint32_t address, std::string_view text) override {
        texts[address].assign(text);
        return true;
    }
    int SetExceptionMessage(std::uint32_t address, std::string_view text) override {
        (void)CopyLiteral(address, text);
        return 0;
    }
    void DestroyText(std::uint32_t address) override { texts.erase(address); }
    int RegisterCleanup() override { return 0; }

    std::vector<SkillField> fields;
private:
    std::map<std::uint32_t, std::string> texts;
};

class EventLog final {
public:
    void Construct() {
        if (constructed_) throw std::logic_error("Combat SkillSystem logger already constructed");
        constructed_ = true;
        buffering_ = true;
        threshold_ = 1u;
        for (const auto message : std::array<std::string_view, 7>{
                 "+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+",
                 "+                     Pal4 CombatSystem - Event log                           +",
                 "+                     Dedicate the game to Tequila                            +",
                 "+                             Crimson Zhang                                   +",
                 "+                             2005~2007                                       +",
                 "+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+\n",
                 "CombatSystem skLogger created."})
            Log(1u, message);
    }

    void SetThreshold(std::uint32_t value) {
        RequireConstructed();
        threshold_ = value;
    }

    void SetLogFile(const std::filesystem::path& path, std::uint32_t mode) {
        RequireConstructed();
        if (stream_.is_open()) stream_.close();
        if (!stream_.fail())
            stream_.open(path, std::ios::out |
                ((mode & 0xffu) ? std::ios::app : std::ios::trunc));
        if (!stream_.is_open() || stream_.fail())
            throw std::runtime_error("skLogger::setLogFilename - Failed to open file.");
        stream_.exceptions(std::ios::badbit);
        buffering_ = false;
        for (const auto& entry : pending_)
            if (entry.first <= threshold_) {
                stream_ << entry.second;
                stream_.flush();
            }
        pending_.clear();
    }

    void LogSingletonDestroy(std::uint32_t id, std::string_view name) {
        Log(1u, "singleton-destroy: [ " + std::to_string(id) + " ], [ " +
                    std::string(name) + " ]");
    }

    void Destroy() noexcept {
        if (stream_.is_open()) stream_.close();
        pending_.clear();
        constructed_ = false;
        buffering_ = false;
    }

private:
    void RequireConstructed() const {
        if (!constructed_) throw std::logic_error("Combat SkillSystem logger is not constructed");
    }

    void Log(std::uint32_t level, std::string_view message) {
        RequireConstructed();
        if (level > threshold_) return;
        const auto now = std::time(nullptr);
        const auto* sampled = std::localtime(&now);
        if (!sampled) return;
        const auto local = *sampled;
        const CombatLogTime time{
            static_cast<std::uint32_t>(local.tm_sec),
            static_cast<std::uint32_t>(local.tm_min),
            static_cast<std::uint32_t>(local.tm_hour),
            static_cast<std::uint32_t>(local.tm_mday),
            static_cast<std::uint32_t>(local.tm_mon),
            static_cast<std::uint32_t>(local.tm_year)};
        auto formatted = FormatCombatLogEntry(time, level, message);
        if (buffering_) pending_.emplace_back(level, std::move(formatted));
        else {
            stream_ << formatted;
            stream_.flush();
        }
    }

    std::uint32_t threshold_{1u};
    bool constructed_{}, buffering_{};
    std::ofstream stream_;
    std::vector<std::pair<std::uint32_t, std::string>> pending_;
};
}

struct CombatSkillSystemOwner::Impl final {
    struct SkillCatalog final : ISkillDataLookupRuntime {
        struct Index final { std::int32_t id{}; std::uint32_t position{}; };
        static_assert(sizeof(Index) == 8u);

        ObjectMemory& memory;
        std::vector<std::uint32_t> allocations;
        std::uint32_t catalog{}, fallback{};
        std::size_t count{};

        explicit SkillCatalog(ObjectMemory& object_memory) : memory(object_memory) {}
        ~SkillCatalog() { Release(); }

        std::uint32_t Allocate(std::uint32_t bytes) {
            const auto address = memory.Allocate(bytes);
            try { allocations.push_back(address); }
            catch (...) { (void)memory.Free(address); throw; }
            return address;
        }
        void Release() noexcept {
            while (!allocations.empty()) {
                try { (void)memory.Free(allocations.back()); }
                catch (...) { std::terminate(); }
                allocations.pop_back();
            }
            catalog = fallback = 0u;
            count = 0u;
        }

        std::uint32_t ReadWord(std::uint32_t address) override {
            return memory.ReadDword(address);
        }

        std::uint32_t Find(std::int32_t id) {
            if (!catalog) throw std::logic_error("Combat Skill catalog is not available");
            return SkillDataLookup::FindSkill(catalog, id, *this);
        }
        void Initialize(const OriginalCombatData& source) { Build(source); }
        std::uint32_t Resolve(std::uint32_t record) const {
            if (record == 0u) return fallback;
            const auto table = memory.ReadDword(catalog + 4u);
            const auto first = memory.ReadDword(table + 96u);
            const auto end = memory.ReadDword(table + 100u);
            if (record < first || record >= end || (record - first) % 132u != 0u)
                throw std::invalid_argument("foreign Combat Skill record");
            return record;
        }

    private:
        void Build(const OriginalCombatData& source) {
            if (source.skills.empty())
                throw std::invalid_argument("original Combat Skill catalog is empty");

            SkillSchema schema;
            (void)SkillParameterTextRegistry::Initialize(schema);
            SkillPropertyRegistry registry;
            (void)registry.Initialize(schema);
            if (schema.fields.empty()) throw std::logic_error("Combat Skill schema is empty");
            for (const auto& field : schema.fields)
                if (field.offset % 4u || field.offset + (field.type == 2u ? 16u : 4u) > 132u)
                    throw std::logic_error("Combat Skill field exceeds original record");

            if (source.skills.size() > UINT32_MAX / 132u ||
                source.skills.size() > UINT32_MAX / 8u)
                throw std::length_error("Combat Skill catalog is too large");
            count = source.skills.size();
            const auto records = Allocate(static_cast<std::uint32_t>(count * 132u));
            const auto index = Allocate(static_cast<std::uint32_t>(count * 8u));
            std::uint32_t position{};
            for (const auto& [id, source_record] : source.skills) {
                const auto record = records + position * 132u;
                for (const auto& field : schema.fields) {
                    const auto* value = source_record.Find(field.name);
                    if (!value) throw std::runtime_error("Combat Skill field missing: " + field.name);
                    const auto address = record + field.offset;
                    if (field.type == 1u) {
                        memory.WriteDword(address, std::get<std::uint32_t>(*value));
                    } else if (field.type == 3u) {
                        memory.WriteDword(address, std::bit_cast<std::uint32_t>(std::get<float>(*value)));
                    } else {
                        const auto& text = std::get<std::string>(*value);
                        if (text.empty()) continue;
                        if (text.size() > UINT32_MAX - 2u)
                            throw std::length_error("Combat Skill text is too large");
                        const auto text_storage = Allocate(static_cast<std::uint32_t>(text.size() + 2u));
                        memory.WriteByte(text_storage, 0xfeu);
                        for (std::size_t i = 0u; i < text.size(); ++i)
                            memory.WriteByte(text_storage + 1u + static_cast<std::uint32_t>(i),
                                static_cast<std::uint8_t>(text[i]));
                        memory.WriteByte(text_storage + 1u + static_cast<std::uint32_t>(text.size()), 0u);
                        memory.WriteDword(address + 4u, text_storage + 1u);
                        memory.WriteDword(address + 8u, static_cast<std::uint32_t>(text.size()));
                        memory.WriteDword(address + 12u, static_cast<std::uint32_t>(text.size()));
                    }
                }
                memory.WriteDword(index + position * 8u, std::bit_cast<std::uint32_t>(id));
                memory.WriteDword(index + position * 8u + 4u, position);
                ++position;
            }

            const auto table = Allocate(35u * 4u);
            memory.WriteDword(table + 8u, index);
            memory.WriteDword(table + 12u, index + static_cast<std::uint32_t>(count * 8u));
            memory.WriteDword(table + 16u, index + static_cast<std::uint32_t>(count * 8u));
            memory.WriteDword(table + 96u, records);
            memory.WriteDword(table + 100u, records + static_cast<std::uint32_t>(count * 132u));
            memory.WriteDword(table + 104u, records + static_cast<std::uint32_t>(count * 132u));
            catalog = Allocate(2u * 4u);
            memory.WriteDword(catalog + 4u, table);
            fallback = Allocate(132u);
        }
    };

    class EventRuntime final : public ICombatEventRegistryInitRuntime,
                              public ICombatEventDataRegistryRuntime,
                              public ICombatEventPropertyRuntime {
    public:
        ObjectMemory& memory;
        const std::vector<NativePlayerBasicField> basic;
        const std::vector<ScriptBindingSpec> bindings;
        std::size_t registrations{};
        bool ready{}, registered_once{};

        explicit EventRuntime(ObjectMemory& object_memory)
            : memory(object_memory), basic(NativePlayerBasicFieldSchema::Build()),
              bindings(NativePlayerFieldSchema::ScriptBindings()) {}

        void Initialize() {
            registrations = 0u;
            (void)CombatEventRegistryInitializer::Initialize(*this);
            memory.WriteDword(CombatEventDataRegistry::kBase + 78u * 4u, 0xffffffffu);
            std::size_t event_slots{};
            for (std::uint32_t index = 0u; index < 78u; ++index)
                if (memory.ReadDword(CombatEventDataRegistry::kBase + index * 4u))
                    ++event_slots;
            if ((!registered_once && registrations != 77u) || event_slots != 77u ||
                memory.ReadDword(CombatEventDataRegistry::kBase + 78u * 4u) != 0xffffffffu)
                throw std::logic_error("Combat property event registry count mismatch");
            registered_once = true;
            ready = true;
        }

        void WriteWord(std::uint32_t address, std::uint32_t value) override {
            memory.WriteDword(address, value);
        }
        std::uint8_t ReadByte(std::uint32_t address) override {
            return memory.ReadByte(address);
        }
        void WriteByte(std::uint32_t address, std::uint8_t value) override {
            memory.WriteByte(address, value);
        }
        std::uint32_t GameCollection() override { return kGameCollection; }
        std::uint32_t DataCollection() override { return kBindingCollection; }
        std::uint32_t FindElementByName(std::uint32_t collection,
                                        std::string_view name) override {
            if (collection == kGameCollection) {
                const auto it = std::find_if(basic.begin(), basic.end(), [&](const auto& field) {
                    return field.name == name;
                });
                return it == basic.end() ? 0u : 1000u + static_cast<std::uint32_t>(it - basic.begin());
            }
            if (collection == kBindingCollection) {
                const auto it = std::find_if(bindings.begin(), bindings.end(), [&](const auto& field) {
                    return field.name == name;
                });
                return it == bindings.end() ? 0u : 2000u + static_cast<std::uint32_t>(it - bindings.begin());
            }
            throw std::invalid_argument("foreign Combat event property collection");
        }
        void InitializeObject(std::uint32_t object, std::uint32_t first,
                              std::uint32_t second, std::uint32_t kind) override {
            if (object < kEventImageBegin || object + 16u > kEventImageEnd)
                throw std::invalid_argument("foreign Combat event object");
            (void)CombatEventProperty::Construct(object, first, second,
                static_cast<std::uint8_t>(kind), *this);
        }
        std::int32_t RegisterAtExit(std::uint32_t callback) override {
            if (callback < 0x583080u || callback > 0x583540u ||
                (0x583540u - callback) % 16u != 0u)
                throw std::invalid_argument("foreign Combat property event cleanup token");
            ++registrations;
            return 0;
        }

        std::uint32_t ReadWord(std::uint32_t address) override { return memory.ReadDword(address); }
        float GetAsAttribute(EventAttributeValue&, std::uint32_t) override {
            throw std::logic_error("portable Combat actor property receiver is not bound");
        }
        int SetFromAttribute(EventAttributeValue&, std::uint32_t, std::uint32_t) override {
            throw std::logic_error("portable Combat actor property receiver is not bound");
        }
        bool ResetWaitable(std::uint32_t) override {
            throw std::logic_error("Combat property events have no waitable owner");
        }
    };

    class Runtime final : public ISkillSystemLifecycleRuntime,
                          public ISkillSystemDispatchRuntime,
                          public ISingletonRegistrationRuntime,
                          public ISingletonDestroyRuntime,
                          public ISingletonManagerRuntime {
    public:
        Impl& owner;
        SingletonManagerState singleton_state{};
        SingletonManager singleton_manager{singleton_state};
        std::map<std::uint32_t, std::uint32_t> singleton_words;
        std::map<std::uint32_t, std::uint8_t> singleton_bytes;
        std::uint32_t singleton_array{};
        std::uint32_t next_text{0x90000000u};
        ICombatSkillExecutionCallbacks* execution{};
        std::vector<ICombatSkillExecutionCallbacks*> active_executions;
        CombatSkillExecutionRouter router;
        explicit Runtime(Impl& value) : owner(value) {}
        std::uint32_t ReadWord(std::uint32_t address) override { return owner.memory.ReadDword(address); }
        void WriteWord(std::uint32_t address, std::uint32_t value) override {
            owner.memory.WriteDword(address, value);
            if (address == owner.object) owner.logger.SetThreshold(value);
        }
        void WriteByte(std::uint32_t address, std::uint8_t value) override {
            if (address >= 0x90000000u) singleton_bytes[address] = value;
            else owner.memory.WriteByte(address, value);
        }
        std::uint32_t Allocate(std::uint32_t size) override { return owner.Allocate(size); }
        std::uint32_t Free(std::uint32_t address) override {
            if (address == singleton_array) {
                singleton_words.clear();
                singleton_array = 0u;
            }
            return owner.Free(address);
        }
        std::uint8_t UninitializedHeaderByte() override { return 0u; }
        void ConstructEventLogger(std::uint32_t address) override {
            if (!address || address != owner.object)
                throw std::invalid_argument("foreign Combat SkillSystem logger image");
            owner.logger.Construct();
        }
        void CleanupEventLogger(std::uint32_t address) override {
            if (address != owner.object)
                throw std::invalid_argument("foreign Combat SkillSystem logger cleanup");
            owner.logger.Destroy();
        }
        void SetLogFile(std::uint32_t name, std::uint32_t mode) override {
            if (name != SkillSystemEventRegistry::kLogFileAddress || mode != 0u)
                throw std::invalid_argument("Combat SkillSystem log file identity/mode");
            owner.logger.SetLogFile(owner.output_directory / "CombatNSkill.log", mode);
        }
        void InitializeEventObjects() override { owner.events.Initialize(); }
        std::uint32_t TimeGetTime() override { return owner.time_source(); }
        void SeedRandomNumberGenerator(std::uint32_t value) override {
            owner.random.Seed(value);
            owner.seed = value;
        }
        std::uint32_t SingletonManagerInstance() override { return 0x8fa000u; }
        std::uint32_t RegisterSingleton(std::uint32_t manager, std::uint32_t name,
                                        std::uint32_t id, std::uint32_t factory,
                                        std::uint32_t cleanup) override {
            if (manager != SingletonManagerInstance() || name != SkillSystemLifecycle::kSingletonName ||
                id != SkillSystemLifecycle::kSingletonId || factory != 0x58a050u ||
                cleanup != 0x58a0b0u)
                throw std::invalid_argument("Combat SkillSystem singleton registration mismatch");
            return singleton_manager.Register("CombatSkillSystem", id, factory, cleanup, *this);
        }

        void ThrowRange() override { throw std::out_of_range("Combat singleton text range"); }
        std::uint8_t ReadByte(std::uint32_t address) override {
            const auto it = singleton_bytes.find(address);
            if (it == singleton_bytes.end()) ThrowRange();
            return it->second;
        }
        std::string FormatTypeLabel(const char* type_name, std::uint32_t factory,
                                    std::uint32_t type_info) override {
            if (!type_name || factory != 0x58a050u || type_info != 0x58a0b0u)
                throw std::invalid_argument("Combat SkillSystem singleton label");
            return type_name;
        }
        void SetErrorFlag(SingletonRegistrationEntry& entry, std::uint8_t flag) override {
            entry.status = (entry.status & 0xffffff00u) | flag;
        }
        bool AllocateText(SingletonRegistrationEntry& entry, std::uint32_t length,
                          std::uint8_t mode) override {
            if (mode != 1u || length > 1024u || next_text > 0xfffffff0u - length)
                return false;
            const auto reference = next_text;
            next_text += length + 16u;
            singleton_bytes[reference] = 1u;
            entry.text = reference + 1u;
            entry.text_capacity = length;
            return true;
        }
        void CopyText(std::uint32_t destination, std::string_view text) override {
            for (std::size_t i = 0; i < text.size(); ++i)
                singleton_bytes[destination + static_cast<std::uint32_t>(i)] =
                    static_cast<std::uint8_t>(text[i]);
        }
        void SetTextSize(SingletonRegistrationEntry& entry, std::uint32_t length) override {
            if (length > entry.text_capacity) throw std::length_error("Combat singleton label size");
            entry.text_length = length;
        }
        std::uint32_t ReadDword(std::uint32_t address) override {
            const auto it = singleton_words.find(address);
            if (it == singleton_words.end()) throw std::out_of_range("Combat singleton word");
            return it->second;
        }
        std::uint32_t Create(std::uint32_t factory) override {
            if (factory != 0x58a050u) throw std::invalid_argument("foreign singleton factory");
            return owner.ConstructObject();
        }
        void Insert(std::uint32_t end, std::uint32_t count,
                    const SingletonRegistrationEntry& entry) override {
            if (count != 1u || end != singleton_state.end)
                throw std::logic_error("Combat singleton insertion range");
            if (!singleton_array) singleton_array = owner.Allocate(28u);
            const auto element = singleton_array;
            singleton_words[element] = entry.status;
            singleton_words[element + 4u] = entry.text;
            singleton_words[element + 8u] = entry.text_length;
            singleton_words[element + 12u] = entry.text_capacity;
            singleton_words[element + 16u] = entry.singleton_id;
            singleton_words[element + 20u] = entry.instance;
            singleton_words[element + 24u] = entry.type_info;
            if (entry.text) {
                const auto reference = entry.text - 1u;
                const auto refs = ReadByte(reference);
                if (!refs || refs == 0xffu)
                    throw std::logic_error("Combat singleton label reference count");
                WriteByte(reference, static_cast<std::uint8_t>(refs + 1u));
            }
            singleton_state.begin = element;
            singleton_state.end = element + 28u;
            singleton_state.capacity = singleton_state.end;
        }
        void FreeText(std::uint32_t address) override { singleton_bytes.erase(address); }
        void SortByDescendingId(std::uint32_t begin, std::uint32_t end) override {
            if (begin != singleton_state.begin || end != singleton_state.end ||
                end - begin != 28u)
                throw std::logic_error("Combat singleton sort range");
        }
        void LogDestroy(std::uint32_t id, std::uint32_t name, const char* source,
                        const char* format, std::uint32_t line) override {
            if (id != SkillSystemLifecycle::kSingletonId || name != ReadDword(singleton_state.begin + 4u) ||
                !source || std::string_view(source) !=
                    "D:\\VcProject\\Pal4\\project\\Sourcecode\\Scl\\scl_Singleton.cpp" ||
                !format || std::string_view(format) !=
                    "FILE:  [%s]\nLINE:  [%d]\nINFO:  singleton-destroy: [ %d ], [ %s ]\n\n\n" ||
                line != 64u)
                throw std::logic_error("foreign Combat singleton destroy log");
            const auto length = ReadDword(singleton_state.begin + 8u);
            std::string label;
            label.reserve(length);
            for (std::uint32_t i = 0; i < length; ++i)
                label.push_back(static_cast<char>(ReadByte(name + i)));
            owner.logger.LogSingletonDestroy(id, label);
        }
        void InvokeDestroy(std::uint32_t callback, std::uint32_t argument) override {
            if (callback != 0x58a0b0u || argument != owner.object)
                throw std::invalid_argument("Combat SkillSystem destroy callback");
            owner.DestroyObject(argument);
        }
        std::uint32_t ReleaseTextRecord(std::uint32_t element) override {
            const auto text = ReadDword(element + 4u);
            if (text) {
                const auto reference = text - 1u;
                const auto refs = ReadByte(reference);
                if (refs > 1u) WriteByte(reference, static_cast<std::uint8_t>(refs - 1u));
                else FreeText(reference);
            }
            return element;
        }
        void DestroyAll() override {
            if (singleton_state.begin != singleton_state.end)
                (void)singleton_manager.DestroyAll(0x8fa000u, *this);
        }
        std::uint32_t ResolveReferenceByte(std::uint32_t element,
                                           std::uint32_t value) override {
            (void)element;
            return value - 1u;
        }
        void WriteDword(std::uint32_t address, std::uint32_t value) override {
            singleton_words[address] = value;
        }
        void DisposeElement(std::uint32_t, std::uint32_t, std::uint32_t) override {
            throw std::logic_error("unexpected Combat singleton shared text disposal");
        }
        std::uint32_t LookupSkill(std::uint32_t id) override {
            return owner.skills.Find(std::bit_cast<std::int32_t>(id));
        }
        void ActorEvent(std::uint32_t slot, std::uint32_t actor,
                        std::uint32_t skill, std::uint32_t id,
                        std::uint32_t target) override {
            if (!execution) throw std::logic_error("Combat skill actor event dispatch is not bound");
            execution->ActorEvent(slot,actor,skill,id,target);
        }
        void TargetEvent(std::uint32_t slot, std::uint32_t target,
                         std::uint32_t actor, std::uint32_t skill,
                         std::uint32_t id) override {
            if (!execution) throw std::logic_error("Combat skill target event dispatch is not bound");
            execution->TargetEvent(slot,target,actor,skill,id);
        }
        void InvokeCallback(std::uint32_t callback, std::uint32_t skill,
                            std::uint32_t context, std::uint32_t actor,
                            std::uint32_t target) override {
            if (!execution) throw std::logic_error("portable Combat callback token has no actor provider");
            execution->InvokeCallback(callback,skill,context,actor,target);
        }
    };

    std::array<std::uint32_t, kEventImageWords> event_image{};
    const OriginalCombatData& original_data;
    ObjectMemory memory;
    RandomNumberGenerator& random;
    std::filesystem::path output_directory;
    TimeSource time_source;
    EventLog logger;
    EventRuntime events;
    SkillCatalog skills;
    Runtime runtime;
    std::vector<std::uint32_t> allocations;
    std::uint32_t event_image_address{}, object{}, seed{};
    SkillSystemGlobals skill_globals{};
    bool event_owner_ready{}, initializing{};

    static ObjectMemoryLimits Limits() {
        ObjectMemoryLimits limits;
        limits.first = kEventImageBegin;
        limits.limit = 0x90000000u;
        limits.bytes = 64u * 1024u * 1024u;
        limits.allocations = 100000u;
        return limits;
    }

    Impl(const OriginalCombatData& original, RandomNumberGenerator& game_random,
         std::filesystem::path output, TimeSource time)
        : original_data(original), memory(Limits()), random(game_random), output_directory(std::move(output)),
          time_source(time ? std::move(time) : TimeSource{[] {
              return static_cast<std::uint32_t>(std::chrono::duration_cast<
                  std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
          }}), events(memory), skills(memory), runtime(*this) {
        event_image_address = memory.MapBorrowed(event_image);
        if (event_image_address != kEventImageBegin)
            throw std::logic_error("portable Combat event globals did not retain their logical identity");
        if (output_directory.empty())
            throw std::invalid_argument("Combat SkillSystem requires an output directory");
        skills.Initialize(original);
    }

    ~Impl() {
        try { Destroy(); }
        catch (...) { std::terminate(); }
        skills.Release();
        while (!allocations.empty()) {
            (void)memory.Free(allocations.back());
            allocations.pop_back();
        }
        if (event_image_address) memory.UnmapBorrowed(event_image_address);
    }

    std::uint32_t Allocate(std::uint32_t size) {
        const auto address = memory.Allocate(size);
        try { allocations.push_back(address); }
        catch (...) { (void)memory.Free(address); throw; }
        if (initializing && !object) object = address;
        return address;
    }
    std::uint32_t Free(std::uint32_t address) {
        if (!address) return 0u;
        const auto it = std::find(allocations.begin(), allocations.end(), address);
        if (it == allocations.end()) throw std::invalid_argument("foreign SkillSystem allocation");
        const auto result = memory.Free(address);
        allocations.erase(it);
        return result;
    }

    std::uint32_t ConstructObject() {
        if (object) throw std::logic_error("Combat SkillSystem already constructed");
        std::filesystem::create_directories(output_directory);
        event_owner_ready = false;
        initializing = true;
        try {
            const auto address = SkillSystemLifecycle::Construct(runtime);
            if (!address) throw std::bad_alloc();
            initializing = false;
            event_owner_ready = true;
            return address;
        } catch (...) {
            const auto failure = std::current_exception();
            initializing = false;
            logger.Destroy();
            object = 0u;
            while (!allocations.empty()) {
                const auto address = allocations.back();
                allocations.pop_back();
                (void)memory.Free(address);
            }
            event_owner_ready = false;
            events.ready = false;
            std::rethrow_exception(failure);
        }
    }

    void Destroy() {
        if (!object) return;
        (void)runtime.singleton_manager.Cleanup(runtime);
        skill_globals = {};
        if (memory.OwnedAllocationCount() != skills.allocations.size() + 1u)
            throw std::logic_error("Combat singleton cleanup left owned memory");
        if (runtime.singleton_array || runtime.singleton_state.begin ||
            runtime.singleton_state.end || runtime.singleton_state.capacity)
            throw std::logic_error("Combat singleton registry cleanup was incomplete");
    }

    void DestroyObject(std::uint32_t expected) {
        if (!object) return;
        if (object != expected) throw std::invalid_argument("foreign Combat SkillSystem cleanup");
        const auto address = object;
        (void)SkillSystemLifecycle::CleanupResource(address, runtime);
        object = 0u;
        event_owner_ready = false;
        events.ready = false;
    }

    std::uint32_t Construct() {
        const auto address = SkillSystemLifecycle::GetInstance(skill_globals, runtime);
        if (!address || address != object || !event_owner_ready)
            throw std::logic_error("Combat SkillSystem singleton factory did not publish its owner");
        return address;
    }
};

CombatSkillSystemOwner::CombatSkillSystemOwner(
    const OriginalCombatData& original, RandomNumberGenerator& random,
    std::filesystem::path output_directory, TimeSource time_source)
    : impl_(std::make_unique<Impl>(original, random,
                                   std::move(output_directory),
                                   std::move(time_source))) {}

CombatSkillSystemOwner::~CombatSkillSystemOwner() = default;
std::uint32_t CombatSkillSystemOwner::Construct() { return impl_->Construct(); }
void CombatSkillSystemOwner::Destroy() { impl_->Destroy(); }
bool CombatSkillSystemOwner::IsConstructed() const noexcept {
    return impl_->object != 0u && impl_->event_owner_ready;
}
RandomNumberGenerator& CombatSkillSystemOwner::Random() const noexcept { return impl_->random; }
std::uint32_t CombatSkillSystemOwner::SkillSystemAddress() const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return impl_->object;
}
std::uint32_t CombatSkillSystemOwner::FindSkill(std::int32_t id) const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return const_cast<Impl::SkillCatalog&>(impl_->skills).Find(id);
}
std::uint32_t CombatSkillSystemOwner::ReadSkillWord(std::uint32_t address) const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return impl_->memory.ReadDword(address);
}
std::uint8_t CombatSkillSystemOwner::ReadSkillByte(std::uint32_t address) const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return impl_->memory.ReadByte(address);
}
std::uint32_t CombatSkillSystemOwner::FindCallback(std::int32_t id) const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return SkillSystemDispatch::FindCallback(impl_->object, id,
                                              const_cast<Impl::Runtime&>(impl_->runtime));
}
std::vector<std::pair<std::int32_t, std::uint32_t>>
CombatSkillSystemOwner::CallbackVector() const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    const auto begin = impl_->memory.ReadDword(impl_->object + 2348u);
    const auto end = impl_->memory.ReadDword(impl_->object + 2352u);
    if (end < begin || (end - begin) % 8u != 0u)
        throw std::logic_error("Combat SkillSystem callback vector is malformed");
    std::vector<std::pair<std::int32_t, std::uint32_t>> result;
    result.reserve((end - begin) / 8u);
    for (auto entry = begin; entry != end; entry += 8u)
        result.emplace_back(std::bit_cast<std::int32_t>(impl_->memory.ReadDword(entry)),
                            impl_->memory.ReadDword(entry + 4u));
    return result;
}
std::uint32_t CombatSkillSystemOwner::PropertyEvent(std::uint32_t index) const {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem is not constructed");
    return CombatEventDataRegistry::Lookup(index,
        const_cast<Impl::EventRuntime&>(impl_->events));
}
std::uint32_t CombatSkillSystemOwner::Seed() const noexcept { return impl_->seed; }
const OriginalCombatData& CombatSkillSystemOwner::OriginalData() const noexcept {
    return impl_->original_data;
}
std::size_t CombatSkillSystemOwner::SkillCount() const noexcept { return impl_->skills.count; }
std::size_t CombatSkillSystemOwner::PropertyEventCount() const noexcept {
    return impl_->event_owner_ready && impl_->events.ready ? 77u : 0u;
}

void CombatSkillSystemOwner::BindExecution(ICombatSkillExecutionCallbacks& execution) {
    if (!IsConstructed()) throw std::logic_error("Combat SkillSystem must be constructed before execution binding");
    impl_->runtime.router.Bind(execution);
}

void CombatSkillSystemOwner::UnbindExecution(ICombatSkillExecutionCallbacks& execution) {
    const auto& active=impl_->runtime.active_executions;
    if (std::find(active.begin(),active.end(),&execution)!=active.end())
        throw std::logic_error("active Combat SkillSystem execution unbind");
    impl_->runtime.router.Unbind(execution);
}
void CombatSkillSystemOwner::RegisterExecutionToken(ICombatSkillExecutionCallbacks& execution,std::uint32_t token) {
    impl_->runtime.router.Register(execution,token);
}
void CombatSkillSystemOwner::UnregisterExecutionToken(ICombatSkillExecutionCallbacks& execution,std::uint32_t token) {
    impl_->runtime.router.Unregister(execution,token);
}

void CombatSkillSystemOwner::ProcessSkillById(std::int32_t skill_id,
    std::uint32_t context,std::uint32_t actor,std::uint32_t target) {
    if (!IsConstructed() || impl_->runtime.router.Empty())
        throw std::logic_error("Combat SkillSystem execution is not bound");
    const auto skill = FindSkill(skill_id);
    if (!skill) throw std::out_of_range("Combat Skill record is absent: id="+
        std::to_string(skill_id));
    ProcessSkillRecord(skill,context,actor,target);
}
void CombatSkillSystemOwner::ProcessSkillRecord(std::uint32_t skill_record,
    std::uint32_t context,std::uint32_t actor,std::uint32_t target,
    ICombatSkillExecutionCallbacks* explicit_owner) {
    if (!IsConstructed() || impl_->runtime.router.Empty())
        throw std::logic_error("Combat SkillSystem execution is not bound");
    if (!skill_record) throw std::invalid_argument("Combat Skill record is zero");
    const auto record=impl_->skills.Resolve(skill_record);
    if (record==impl_->skills.fallback)
        throw std::invalid_argument("Combat Skill fallback record cannot be dispatched");
    auto& runtime=impl_->runtime;
    auto& selected=runtime.router.Resolve(context,actor,target,
        explicit_owner ? explicit_owner : (!context && !actor && !target ? runtime.execution : nullptr));
    runtime.active_executions.push_back(&selected);
    struct Restore {ICombatSkillExecutionCallbacks*& slot;ICombatSkillExecutionCallbacks* previous;
        std::vector<ICombatSkillExecutionCallbacks*>& active;
        ~Restore(){active.pop_back();slot=previous;}} restore{runtime.execution,runtime.execution,runtime.active_executions};
    runtime.execution=&selected;
    (void)SkillSystemDispatch::ProcessChain(impl_->object,record,context,actor,
                                           target,runtime);
}

}  // namespace pal4::portable
