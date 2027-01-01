#include "combat_bridge.h"
#include "core/mods/post_reload.h"
#include "mod_runtime.h"
#include "dynamic_world.h"
#include "core/session/world_spawns_port.h"
#include "rule_bridge.h"
#include "p0_bridge.h"
#include "database_mount.h"
#include "core/mods/combat_policy_file.h"
#include "party_bridge.h"
#include "native_bridge.h"
#include "frame_bridge.h"
#include "core/mods/party.h"
#include "core/resources/mounted_resource.h"
#include "dev_provider.h"
#include "dev_commit.h"
#include "content_provider.h"
#include "core/session/interaction.h"
#include "core/extensions/actors/actor_assets.h"
#include "physical_json.h"
#include "core/combat/physical_provider.h"
#include "core/mods/engine_hooks.h"
#include <cstring>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace pal4 {
namespace {
using Bridge = decltype(&pal4_combat_v1);
Bridge engine_bridge() {
#ifdef _WIN32
    // The executable's own host only. Never search the working directory,
    // a player profile, PATH, or a package for a native library.
    static const auto bridge = [] {
        auto dll = LoadLibraryExW(L"pal4_combat_host.dll", nullptr,
            LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) throw std::runtime_error("Missing engine pal4_combat_host.dll");
        auto entry = GetProcAddress(dll,"pal4_combat_v1");
        if (!entry) {
            FreeLibrary(dll);
            throw std::runtime_error("Missing pal4_combat_v1 host ABI");
        }
        return reinterpret_cast<Bridge>(entry);
    }();
    return bridge;
#else
    return pal4_combat_v1;
#endif
}

std::string option(const char* name) {
#ifdef _WIN32
    const std::wstring key(name,name + std::char_traits<char>::length(name));
    const auto* value = _wgetenv(key.c_str());
    if (!value) return {};
    const auto utf8 = std::filesystem::path(value).u8string();
    return std::string(utf8.begin(),utf8.end());
#else
    const auto* value = std::getenv(name);
    return value ? value : "";
#endif
}

struct HostMount final : portable::ResourceMount {
    Pal4MountV1 api{};
    ~HostMount() override { if(api.release)api.release(api.handle); }
    bool lookup(const char* path,std::uint64_t& size) const override {
        const int found=api.lookup(api.handle,path,&size);
        if(found<0)throw std::runtime_error("MOD resource lookup failed");
        return found!=0;
    }
    void read(const char* path,std::uint64_t pos,std::span<std::uint8_t> bytes) const override {
        if(api.read(api.handle,path,pos,reinterpret_cast<char*>(bytes.data()),bytes.size()))
            throw std::runtime_error(std::string("MOD resource integrity/read failure: ")+path);
    }
};

class ModRuntime final {
    std::shared_ptr<HostMount> mount_;
    Bridge bridge_ = engine_bridge();
    void* session_{};
    CombatDamagePair request(const char* op, const std::string& data = {}) {
        CombatDamagePair result{};
        char error[4096]{};
        if (bridge_(&session_,op,data.c_str(),&result.main,&result.secondary,error,sizeof(error)))
            throw std::runtime_error(std::string("combat.physical: ")+error);
        return result;
    }
    void finish(const char* op) noexcept {
        char error[4096]{};
        if (bridge_(&session_,op,"",nullptr,nullptr,error,sizeof(error)))
            std::fprintf(stderr,"[combat.mod] %s: %s\n",op,error);
    }
public:
    explicit ModRuntime(bool chapter=false) {
        nlohmann::json options={{"chapter",chapter}};
#ifdef _WIN32
        // Private engine slots share the manager's CAS, not its VM or library.
        auto store=option("PAL4_MOD_STORE");
        if(!store.empty())options["store"]=std::move(store);
#endif
        for (auto [name,key] : {std::pair{"PAL4_MOD_ROOT","root"}, {"PAL4_MOD_LOG","log"},
                                {"PAL4_MOD_STEPS","steps"}}) {
            auto path = option(name);
            if (!path.empty()) options[key] = path;
        }
        if (!options.contains("root"))
            throw std::runtime_error("Missing combat.physical provider: set PAL4_MOD_ROOT");
        request("open",options.dump());
    }
    void publish_mount() {
        auto mount=std::make_shared<HostMount>();
        char buffer[sizeof(Pal4MountV1)]{};
        if(bridge_(&session_,"mounts.v1","",nullptr,nullptr,buffer,sizeof(buffer)))
            throw std::runtime_error("Engine requires mounts.v1 host ABI");
        std::memcpy(&mount->api,buffer,sizeof(buffer));
        portable::gameResources.publish(mount);
        mount_=std::move(mount);
        ++mods::contentRevision;
    }
    ~ModRuntime() {
        if(mount_) {
            portable::MountDatabasePlan({});
            mods::combatPolicy::current()={};
            mods::rules::clear();
            mods::native::clear();
            mods::v2::clear();
            portable::gameResources.withdraw(mount_.get());
            ++mods::contentRevision;
            interaction::vitalOwner=nullptr;
            mods::dispatchEngine=nullptr;
            mods::ActiveParty().clear();
            mods::readActorPayload=nullptr;mods::originalActorShadow=nullptr;
#ifndef PAL4_MOD_HEADLESS_RUNTIME
            portable::worldSpawnStage=nullptr;portable::worldSpawnEncounter=nullptr;mods::ResetWorldSpawns();
#endif
        }
        finish("close");
    }
    std::int32_t engine(mods::EnginePoint point,std::int32_t input) noexcept {
        static_assert(sizeof(input)==sizeof(float));
        float slot;
        std::memcpy(&slot,&input,sizeof(input));
        char message[256]{};
        if (bridge_(&session_,"engine.i32",mods::engine_sites[static_cast<unsigned>(point)].key,
                    &slot,nullptr,message,sizeof(message))) return input;
        std::memcpy(&input,&slot,sizeof(input));
        return input;
    }
    bool native(const char* key,std::int32_t& value) noexcept {
        float slot;
        std::memcpy(&slot,&value,sizeof(value));
        char message[256]{};
        if(bridge_(&session_,"native.i32",key,&slot,nullptr,message,sizeof(message)))return false;
        std::memcpy(&value,&slot,sizeof(value));
        return true;
    }
    bool frame(const char* key,Pal4FrameV2& api) noexcept {
        char message[256]{};
        return !bridge_(&session_,"native.frame",key,reinterpret_cast<float*>(&api),nullptr,message,sizeof(message));
    }
    bool bindPost(mods::PostBindingV1 binding) noexcept {
        char message[256]{};
        return !bridge_(&session_,"post.bind.v1","",reinterpret_cast<float*>(&binding),nullptr,message,sizeof(message));
    }
    std::string developer(const std::string& payload) {
        char buffer[4096];
        const auto rc = bridge_(&session_,"dev",payload.c_str(),nullptr,nullptr,buffer,sizeof(buffer));
        if (!rc) return buffer;
        if (rc != 2) throw std::runtime_error(buffer);
        // A lock or trace can exceed the inline buffer. Read it once; do not
        // resubmit apply or beginReplay if its response didn't fit.
        std::string reply(std::stoull(buffer), '\0');
        if (bridge_(&session_,"dev.read","",nullptr,nullptr,reply.data(),reply.size()))
            throw std::runtime_error(reply.c_str());
        reply.pop_back();
        return reply;
    }
    std::optional<std::vector<std::uint8_t>> actor(std::string_view path) {
        std::string member(path);
        for(auto& c:member){
            if(c=='\\')c='/';
            else if(c>='A' && c<='Z')c+='a'-'A';
        }
        if(member.empty() || member.find('\0')!=std::string::npos)return {};
        char size[1024]{};
        const auto rc=bridge_(&session_,"actor",member.c_str(),nullptr,nullptr,size,sizeof(size));
        if(rc==3)return {};
        if(rc!=2)throw std::runtime_error(size);
        const auto n=std::stoull(size);
        if(n<9 || n>(32u<<20))throw std::runtime_error("Invalid actor payload size");
        std::vector<std::uint8_t> bytes(n);
        if(bridge_(&session_,"actor.read","",nullptr,nullptr,reinterpret_cast<char*>(bytes.data()),n))
            throw std::runtime_error("Failed to fetch signed actor: "+member);
        return bytes;
    }
    void Begin() { request("begin"); }
    CombatDamagePair Evaluate(const PhysicalInput& input) {
        return request("evaluate",nlohmann::json(input).dump());
    }
    void End(bool success) noexcept { finish(success ? "commit" : "abort"); }
};
class PhysicalProvider final : public IPhysicalDamageProvider {
    std::shared_ptr<ModRuntime> runtime_;
public:
    explicit PhysicalProvider(std::shared_ptr<ModRuntime> runtime):runtime_(std::move(runtime)) {}
    void Begin() override { runtime_->Begin(); }
    CombatDamagePair Evaluate(const PhysicalInput& input) override { return runtime_->Evaluate(input); }
    void End(bool success) noexcept override { runtime_->End(success); }
};
thread_local std::weak_ptr<ModRuntime> current;
thread_local std::weak_ptr<PhysicalProvider> currentPhysical;
void refreshNative(ModRuntime& provider) {
    const auto status=nlohmann::json::parse(provider.developer(R"({"op":"status"})"));
    mods::rules::install(status.at("lock"));
    mods::combatPolicy::Builder policies;
    for(auto& [key,file]:mods::SelectedContent("rules/combat-policy/"))
        policies.add(status.at("lock"),file.package,nlohmann::json::parse(file.text));
    mods::combatPolicy::current()=std::move(policies.policy);
    mods::v2::install(status.at("lock"),[](const char* key,Pal4FrameV2& api) noexcept {
        if(auto live=current.lock())return live->frame(key,api);
        return false;
    });
    mods::native::install(status.at("lock"),[](const char* key,std::int32_t& value) noexcept {
        if(auto live=current.lock())return live->native(key,value);
        return false;
    });
}
} // namespace
std::string mods::SaveProfileKey() {
    auto runtime=current.lock();
    if(!runtime)return {};
    const auto status=nlohmann::json::parse(runtime->developer(R"({"op":"status"})"));
    const auto& lock=status.at("lock");
    const auto key=lock.value("saveBranch",std::string{});
    // Internal selection token, not a filesystem path; never use a package ID.
    return !key.empty() && lock.contains("saveRouter") ? "empty:"+key : key;
}
bool mods::HasModRuntime() noexcept { return !current.expired(); }
bool mods::BindPostCompiler(mods::PostBindingV1 binding) noexcept {
    if(auto live=current.lock())return live->bindPost(binding);
    return false;
}
std::shared_ptr<void> mods::AcquireModRuntime() {
    if(auto live=current.lock())return live;
    if(option("PAL4_MOD_ROOT").empty())return {};
    auto created=std::make_shared<ModRuntime>(true);
    created->publish_mount();
    current=created;
    interaction::vitalOwner=[]()->interaction::VitalOwner{
        const auto file=mods::GetContent("interaction/save-point");
        if(file && nlohmann::json::parse(file->text).value("persistence","")=="vitals/1")
            return {file->package,file->author};
        return {};
    };
    mods::InstallDatabaseRules();
#ifndef PAL4_MOD_HEADLESS_RUNTIME
    portable::worldSpawnStage=&mods::StageWorldSpawns;
    portable::worldSpawnEncounter=&mods::WorldSpawnEncounter;
#endif
    refreshNative(*created);
    mods::RefreshParty();
    mods::dispatchEngine=[](mods::EnginePoint point,std::int32_t input) noexcept {
        if(auto live=current.lock())return live->engine(point,input);
        return input;
    };
    mods::originalActorShadow=[](std::string_view model)->std::pair<std::string,std::string> {
        if(auto live=current.lock()){
            auto result=nlohmann::json::parse(live->developer(nlohmann::json{{"op","actor.originalShadow"},{"model",model}}.dump()));
            if(result.contains("error"))throw std::runtime_error("Original shadow request failed");
            if(result.at("contract").is_null())return {};
            return {result.at("contract").at("body").get<std::string>(),result.at("contract").at("shadow").get<std::string>()};
        }
        return {};
    };
    mods::readActorPayload=[](std::string_view path)->std::optional<std::vector<std::uint8_t>>{
        if(auto live=current.lock())return live->actor(path);
        return {};
    };
    return created;
}
std::unique_ptr<IPhysicalDamageProvider> CreatePhysicalProvider() {
    return std::make_unique<PhysicalProvider>(std::make_shared<ModRuntime>());
}
std::shared_ptr<IPhysicalDamageProvider> AcquirePhysicalProvider() {
    if(auto live=currentPhysical.lock())return live;
    auto lease=mods::AcquireModRuntime();
    if(!lease)return {};
    auto created=std::make_shared<PhysicalProvider>(std::static_pointer_cast<ModRuntime>(lease));
    currentPhysical=created;
    return created;
}

std::optional<mods::TextContent> mods::GetContent(std::string_view key) {
    const auto active=current.lock();
    if(!active)return {};
    using Json=nlohmann::json;
    const auto value=Json::parse(active->developer(Json{{"op","signedText"},{"key",key}}.dump()));
    if(value.is_null())return {};
    if(value.contains("error"))throw std::runtime_error(value.at("error").dump());
    const auto& ref=value.at("handle");
    return TextContent{ref.at("source").get<std::string>(),value.at("author").get<std::string>(),
        value.at("digest").get<std::string>(),value.at("lock").get<std::string>(),
        value.at("text").get<std::string>(),ref.at("generation").get<std::uint64_t>()};
}

std::string mods::DevRequest(const std::string& request) {
    auto live = current.lock();
    if (!live)
        return R"({"error":{"code":"runtime.inactive","message":"No combat provider on this thread"}})";
    if (request.find('\0') != std::string::npos)
        return R"({"error":{"code":"request.invalid","message":"Embedded NUL in JSON payload"}})";
    try {
        if(request.find("rules.stats")!=std::string::npos &&
           nlohmann::json::parse(request).value("op","")=="rules.stats")
            return rules::activeRules.counters.dump();
        auto result=live->developer(request);
        if (request!=R"({"op":"progress"})" && request!=R"({"op":"status"})") {
            const auto parsed=nlohmann::json::parse(request,nullptr,false);
            if (mods::PublishesGeneration(parsed, result)) {
                mods::native::clear();
                mods::v2::clear();
                live->publish_mount();
                mods::InstallDatabaseRules();
                refreshNative(*live);
                mods::RefreshParty();
            }
        }
        return result;
    } catch (const std::exception& e) {
        using Json = nlohmann::json;
        return Json{{"error",{{"code","bridge.failure"},{"message",e.what()}}}}
            .dump(-1,' ',false,Json::error_handler_t::replace);
    }
}
} // namespace pal4
