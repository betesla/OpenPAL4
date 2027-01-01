#include "android_mod_assets.h"
#include "app/mods/content_provider.h"
#include "app/mods/mod_runtime.h"
#include "app/mods/slot_storage.h"
#include "app/mods/dev_provider.h"
#include "app/mods/story_rules.h"
#include "app/mods/world/view.h"
#include "core/combat/physical_provider.h"
#include "core/extensions/actors/actor_assets.h"
#include "core/extensions/actors/actors.h"
#include "core/mods/mods.h"
#include "core/mods/paths.h"
#include "core/session/chapter_initializer.h"

#include <android/log.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace pal4::mods {
namespace {
namespace fs = std::filesystem;

// Only the shared host verifies and opens packages. These fields describe
// its resolved snapshot, not a second loader or a launcher inventory.
struct Receipt {
    fs::path root;
    const EngineTrial* trial{};
    fs::path user;
    bool published{};
    std::string mode,branch;
    Json lock;
    std::string hash;
    const char* status = "error";
    ActorReader reader{};
    std::set<std::string> dff;
    Json owners = Json::object();
};
thread_local Receipt* current{};

bool LowerHex(std::string_view value,std::size_t size) {
    return value.size()==size && value.find_first_not_of("0123456789abcdef")==value.npos;
}

void PrivateDirectory(const fs::path& path) {
    fs::create_directory(path);
    if(!fs::is_directory(fs::symlink_status(path)) || fs::canonical(path)!=path)
        throw std::runtime_error("Private engine directory is not local");
}

struct ProbeReady {};
void PublishHealth() {
    const auto& trial=*current->trial;
    if(current->hash!=trial.lockSha256 || current->published)
        throw std::runtime_error("Unexpected Android engine configuration");
    // The receiver promotes its private checkout only after a completed session.
    PrivateDirectory(current->user);
    const auto bytes=Json{{"schema",2},{"status","complete"},{"nonce",trial.nonce},
                          {"mode",current->mode},{"branch",current->branch},
                          {"lockSha256",current->hash},{"probeOnly",trial.probeOnly}}.dump();
    const int dir=open(current->root.c_str(),O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)throw std::runtime_error("Missing Android engine trial");
    constexpr const char* tmp=".health.tmp";
    const int fd=openat(dir,tmp,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0){close(dir);throw std::runtime_error("Cannot stage Android engine receipt");}
    std::size_t used=0;
    while(used<bytes.size()){
        const auto count=write(fd,bytes.data()+used,bytes.size()-used);
        if(count<0 && errno==EINTR)continue;
        if(count<=0)break;
        used+=static_cast<std::size_t>(count);
    }
    const bool complete=used==bytes.size() && fsync(fd)==0;
    const bool closed=close(fd)==0;
    // Android SELinux forbids hard links even in app-private storage. The
    // receiver owns this fresh nonce directory; O_EXCL on the single temp
    // name serializes writers through the atomic rename. Never reuse a receipt.
    struct stat existing{};
    const bool published=complete && closed &&
        fstatat(dir,"health.json",&existing,AT_SYMLINK_NOFOLLOW)<0 && errno==ENOENT &&
        renameat(dir,tmp,dir,"health.json")==0;
    if(!published)unlinkat(dir,tmp,0);
    if(published)fsync(dir);
    close(dir);
    if(!published)throw std::runtime_error("Cannot publish Android engine receipt");
    current->published=true;
}

void WithdrawHealth() noexcept {
    if(!current->published)return;
    const int dir=open(current->root.c_str(),O_DIRECTORY|O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(dir>=0){unlinkat(dir,"health.json",0);close(dir);}
    current->published=false;
}

void PublishSession() noexcept try {
    const auto& sessionRoot = current->root;
    if (sessionRoot.empty()) return;
    using namespace std::chrono;
    Json report = {{"schema", 1}, {"status", current->status}, {"digest", ""}, {"version", ""},
                   {"resources", 0}, {"dff", current->dff}, {"dffOwners", current->owners},
                   {"packages", Json::object()}, {"lockSha256", current->hash},
                   {"timeMs", duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count()}};
    if (!current->hash.empty()) {
        const auto& lock = current->lock;
        const auto& packages = lock.at("packages");
        report["base"] = lock.at("base");
        report["packages"] = packages;
        report["resources"] = lock.at("resources").size();
        // Restrict the legacy single-package fields to one unambiguous
        // extension. New clients must use packages and dffOwners.
        auto id = lock.at("base").get<std::string>();
        if (packages.size() == 2)
            for (const auto& [other, entry] : packages.items())
                if (other != id) { id = other; break; }
        const auto& primary = packages.at(id);
        report["digest"] = primary.at("digest");
        report["version"] = primary.at("version");
    }
    const auto bytes = report.dump();
    if (bytes.size() > 65536) return;
    const auto tmp = ".last-session-" + std::to_string(getpid()) + ".tmp";
    const int dir = open(sessionRoot.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (dir < 0) return;
    unlinkat(dir, tmp.c_str(), 0);
    const int fd = openat(dir, tmp.c_str(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd >= 0) {
        const auto written = write(fd, bytes.data(), bytes.size());
        if (close(fd) != 0 || written != static_cast<ssize_t>(bytes.size()) ||
            renameat(dir, tmp.c_str(), dir, "last-session.json") != 0)
            unlinkat(dir, tmp.c_str(), 0);
    }
    close(dir);
} catch (...) {
    // A full disk, missing directory or serialization failure cannot block play.
}

void Ready(std::string_view hash) {
    if (sha256(current->lock.dump()) != hash)
        throw std::runtime_error("Android player and launcher locks differ");
    current->hash = hash;
    if(current->trial && current->trial->probeOnly)PublishHealth();
    PublishSession();
    __android_log_print(ANDROID_LOG_INFO, "PAL4Mods", "host status=%s lock=%s packages=%zu",
                        current->status, current->hash.c_str(), current->lock.at("packages").size());
    if(current->trial && current->trial->probeOnly)throw ProbeReady{};
}

void TraceDff(std::string_view member, std::size_t count) noexcept try {
    if (current->dff.size() >= 64 || member.size() < 5 || fold(member.substr(member.size()-4)) != ".dff") return;
    auto key = "actors/palactor/" + fold(member);
    std::replace(key.begin(),key.end(),'\\','/');
    const auto& owner = current->lock.at("resources").at(key).get_ref<const std::string&>();
    if (!current->dff.insert(key).second) return;
    current->owners[key] = owner;
    const auto& package = current->lock.at("packages").at(owner);
    __android_log_print(ANDROID_LOG_INFO, "PAL4Mods",
        "actor.asset key=%s source=%s version=%s digest=%s bytes=%zu", key.c_str(), owner.c_str(),
        package.at("version").get_ref<const std::string&>().c_str(),
        package.at("digest").get_ref<const std::string&>().c_str(), count);
    PublishSession();
} catch (...) {
    // Observing a successful host read must never affect the asset.
}

struct Scope {
    Receipt receipt;
    Scope() { current = &receipt; readActorPayload = nullptr; }
    ~Scope() {
        if(receipt.trial)unsetenv(SlotStorage::variable);
        current = nullptr; readActorPayload = nullptr; unsetenv("PAL4_MOD_ROOT");
    }
};
} // namespace

int RunAndroidMods(const fs::path& root, bool skipOnce, int argc, char** argv,
                   sdl_game::PlayerHost& host, sdl_game::RunPlayer run) {
    return RunAndroidSlot(root,skipOnce,argc,argv,host,run,nullptr);
}

int RunAndroidSlot(const fs::path& root, bool skipOnce, int argc, char** argv,
                   sdl_game::PlayerHost& host, sdl_game::RunPlayer run,const EngineTrial* trial) {
    Scope session;
    try {
        if (!root.is_absolute() || root.filename() != "mods" || !fs::is_directory(fs::symlink_status(root)))
            throw std::runtime_error("Missing Android MOD directory");
        auto selected = root / (skipOnce ? "safe" : "live");
        if(trial){
            if(skipOnce || !LowerHex(trial->nonce,32) || !LowerHex(trial->lockSha256,64))
                throw std::runtime_error("Invalid Android engine trial");
            const auto trials=fs::canonical(root)/"trial";
            selected=trials/trial->nonce;
            if(!fs::is_directory(fs::symlink_status(trials)) || !fs::is_directory(fs::symlink_status(selected)) ||
               fs::canonical(selected)!=selected || fs::exists(fs::symlink_status(selected/"health.json")))
                throw std::runtime_error("Invalid or reused private snapshot");
            for(const auto* file:{"profile.json","lock.json","trust.json"})
                if(!fs::is_regular_file(fs::symlink_status(selected/file)))
                    throw std::runtime_error("Missing private snapshot input");
            const auto store=fs::symlink_status(selected/"store");
            if(fs::exists(store) && !fs::is_directory(store))
                throw std::runtime_error("Invalid private block store");
            current->trial=trial;
            current->root=selected;
        }else current->root = root;
        if (!fs::is_directory(fs::symlink_status(selected)) ||
            !fs::is_directory(fs::symlink_status(selected / "library")) ||
            setenv("PAL4_MOD_ROOT", selected.c_str(), 1))
            throw std::runtime_error("Missing Android MOD selection");
        const auto profile = read_json(selected / "profile.json");
        const auto base = profile.at("base").get<std::string>();
        current->lock = read_json(selected / "lock.json");
        const auto& lock = current->lock;
        if (lock.at("base") != base || (skipOnce && base != "pal4.base"))
            throw std::runtime_error("Unexpected Android base selection");
        if(trial){
            if(sha256(lock.dump())!=trial->lockSha256)
                throw std::runtime_error("Wrong engine trial snapshot");
            const auto trust=read_json(selected/"trust.json");
            const auto signer=trust.at(base).get<std::string>();
            if(!LowerHex(signer,64))throw std::runtime_error("Invalid engine trial signer");
            if(!fs::is_regular_file(fs::symlink_status(selected/"handoff.json")))
                throw std::runtime_error("Missing local engine request");
            const auto request=read_json(selected/"handoff.json");
            current->mode=request.at("mode").get<std::string>();
            current->branch=request.at("branch").get<std::string>();
            if(request.at("schema")!=2 || request.at("nonce")!=trial->nonce ||
               request.at("lock")!=trial->lockSha256 || !LowerHex(current->branch,64) ||
               (trial->probeOnly ? current->mode!="probe" :
                 (current->mode!="play" && (current->mode!="continue" || base!="pal4.base"))))
                throw std::runtime_error("Unsupported Android engine request");
            current->user=selected/"save";
            if(!trial->probeOnly && !fs::is_directory(fs::symlink_status(current->user)))
                throw std::runtime_error("Missing engine save checkout");
            const SlotStorage paths{selected,selected/"store",current->user};
            if(setenv(SlotStorage::variable,paths.encode().c_str(),1))
                throw std::runtime_error("Cannot isolate engine storage");
        }
        current->status = skipOnce ? "skipped" :
            (base == "pal4.base" && profile.at("enabled").empty() ? "disabled" : "mounted");
        if (base != "pal4.base" && (lock.at("providers").contains("world.grid") ||
                                    lock.at("resources").contains("world/grid"))) {
            // The grid host verifies the complete signed lock before Ready.
            std::string path = selected.string();
            char program[] = "pal4", option[] = "--world";
            char* args[] = {program, option, path.data(), nullptr};
            const auto result=WorldView(3, args, host, Ready);
            if(result)WithdrawHealth();
            else if(trial)PublishHealth();
            return result;
        }
        auto runtime = AcquireModRuntime();
        if(!runtime)throw std::runtime_error("Missing Android MOD runtime");
        const auto status = parse_json(DevRequest(R"({"op":"status"})"), "host");
        if (status.at("lock") != lock) throw std::runtime_error("Mismatched Android host configuration");
        Ready(status.at("lockSha256").get_ref<const std::string&>());
        current->reader = readActorPayload;
        if (!current->reader) throw std::runtime_error("Missing shared actor bridge");
        readActorPayload = [](std::string_view member) {
            auto payload = current->reader(member);
            if (payload) TraceDff(member, payload->size());
            return payload;
        };
        auto actorLease = actors::Mount(GetContent("actors/wardrobe"));
        portable::ChapterInitializer chapter([](portable::ScriptStack& stack,const std::string& data) {
            if (!InstallStoryRules(stack,fs::path(data)/"script.cpk"))
                throw std::runtime_error("Missing signed initial story policy");
        });
        std::vector<char*> forwarded;
        std::string saves,logs;
        char saveArg[]="--save-root",logArg[]="--logs",resumeArg[]="--continue-background";
        if(trial){
            for(int i=1;i<argc;++i)
                if(std::string_view(argv[i]).starts_with("--continue-background") ||
                   std::string_view(argv[i]).starts_with("--save-root") || std::string_view(argv[i]).starts_with("--logs"))
                    throw std::runtime_error("Engine slot storage may not be overridden");
            PrivateDirectory(selected/"logs");
            saves=current->user.string();
            logs=(selected/"logs").string();
            forwarded.assign(argv,argv+argc);
            if(current->mode=="continue"){forwarded.push_back(resumeArg);++argc;}
            forwarded.insert(forwarded.end(),{saveArg,saves.data(),logArg,logs.data(),nullptr});
            argc+=4;argv=forwarded.data();
        }
        const int result = run(argc, argv, host);
        if (result) { WithdrawHealth(); current->status = "error"; PublishSession(); }
        else if(trial)PublishHealth();
        return result;
    } catch (const ProbeReady&) {
        return 0;
    } catch (...) {
        WithdrawHealth();
        current->status = "error";
        PublishSession();
        throw;
    }
}
} // namespace pal4::mods
