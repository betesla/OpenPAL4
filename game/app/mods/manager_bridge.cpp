#include "ui/game/ui_i18n.h"
#include "manager_bridge.h"
#include "world/view.h"
#include "dev_provider.h"
#include "core/combat/physical_provider.h"
#include "launcher/core/integrity/data_sha256.h"
#include "ui/rmlui/views/mod_settings_bridge.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "launcher/ports/windows/mod_manager.h"
#endif

namespace pal4::mods {
namespace {
namespace fs=std::filesystem;
using Json=nlohmann::json;
std::string env(const char* name){const auto* p=std::getenv(name);return p?p:"";}
fs::path env_path(const char* name){
#ifdef _WIN32
    std::wstring key(name,name+std::char_traits<char>::length(name));
    const auto* value=_wgetenv(key.c_str());return value?fs::path(value):fs::path{};
#else
    return fs::path(env(name));
#endif
}
void set_mod_root(const fs::path& value){
#ifdef _WIN32
    if(_wputenv_s(L"PAL4_MOD_ROOT",value.c_str())!=0)throw std::runtime_error("cannot configure private MOD root");
#else
    if(setenv("PAL4_MOD_ROOT",value.string().c_str(),1)!=0)throw std::runtime_error("cannot configure private MOD root");
#endif
}
std::string read_file(const fs::path& p,std::size_t limit){
    if(!fs::is_regular_file(fs::symlink_status(p)))throw std::runtime_error("managed input is not a regular file");
    std::ifstream in(p,std::ios::binary|std::ios::ate);auto size=in.tellg();
    if(size<0 || static_cast<std::uint64_t>(size)>limit)throw std::runtime_error("managed input size invalid");
    std::string bytes(static_cast<std::size_t>(size),'\0');in.seekg(0);
    if(!in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))throw std::runtime_error("managed input unreadable");return bytes;
}
bool hex(std::string_view value,std::size_t n){
    return value.size()==n && value.find_first_not_of("0123456789abcdef")==value.npos;
}
std::string hash(std::string_view value){launcher::DataSha256 digest;digest.Update(value.data(),value.size());return digest.Finish();}
fs::path option(int argc,char** argv,std::string_view name){
    fs::path value;bool found=false;
    for(int i=1;i<argc;++i)if(argv[i] && name==argv[i]){
        if(found || i+1>=argc || !argv[i+1])throw std::runtime_error("invalid managed path option");
        value=fs::u8path(argv[++i]);found=true;
    }
    if(!found || !value.is_absolute())throw std::runtime_error("missing absolute managed path");
    return fs::weakly_canonical(value);
}
bool is_health(int argc,char** argv){for(int i=1;i<argc;++i)if(argv[i] && std::string_view(argv[i])=="--pal4-engine-health")return true;return false;}

}

bool HealthProbe(int argc,char** argv){
    const bool health=is_health(argc,argv);
    auto lockPath=env_path("PAL4_ENGINE_LOCK");
    if(lockPath.empty()){
        if(health)throw std::runtime_error("managed lock is missing");
        return false;
    }
    if(!lockPath.is_absolute() || lockPath.filename()!="profile.lock")throw std::runtime_error("invalid managed lock path");
    const auto lock=fs::weakly_canonical(lockPath);const auto branch=lock.parent_path();
    if(lock!=fs::weakly_canonical(branch/"profile.lock") ||
       option(argc,argv,"--save-root")!=fs::weakly_canonical(branch/"user") ||
       option(argc,argv,"--logs")!=fs::weakly_canonical(branch/"logs"))
        throw std::runtime_error("managed paths do not match private branch");
    const auto raw=read_file(lock,4u<<20);const auto expectedHash=env("PAL4_ENGINE_LOCK_SHA256");
    const auto slot=env("PAL4_ENGINE_SLOT");
    if(!hex(expectedHash,64) || !hex(slot,64) || hash(raw)!=expectedHash)throw std::runtime_error("managed lock integrity failed");
    const auto expected=Json::parse(raw);
    const auto modroot=branch/"mod-root";
    if(!fs::is_directory(fs::symlink_status(modroot)) || fs::is_symlink(fs::symlink_status(modroot)))
        throw std::runtime_error("private signed MOD configuration missing");
    const auto& providers=expected.at("providers");
    const bool grid=providers.contains("world.grid") &&
        providers.at("world.grid")==Json::array({expected.at("base")});
    const bool worldCommand=argc>=3 && std::string_view(argv[1])=="--world";
    if(grid!=worldCommand || (grid && option(argc,argv,"--world")!=modroot))
        throw std::runtime_error("managed world entry does not match the locked base");
    set_mod_root(modroot);
    if(!health)return false;
    const auto receipt=env_path("PAL4_ENGINE_RECEIPT");const auto challenge=env("PAL4_ENGINE_CHALLENGE");
    if(!receipt.is_absolute() || fs::weakly_canonical(receipt)!=fs::weakly_canonical(branch/"health") ||
       challenge.size()!=194 || !hex(std::string_view(challenge).substr(0,64),64) ||
       challenge.substr(64)!=":"+slot+":"+expectedHash || fs::exists(receipt))
        throw std::runtime_error("invalid managed health challenge");
    // Instantiation verifies all package signatures, dependencies and profile.
    if(grid) {
        CheckWorldHealth(argv[2],expectedHash);
    }else{
        auto provider=AcquirePhysicalProvider();
        const auto state=Json::parse(DevRequest(R"({"op":"status"})"));
        if(state.contains("error") || !state.value("active",false) || !state.contains("lock") || state.at("lock")!=expected ||
           !providers.contains("combat.physical") || providers.at("combat.physical").empty())
            throw std::runtime_error("physical provider or actual lock mismatch");
    }
    std::ofstream out(receipt,std::ios::binary|std::ios::out|std::ios::trunc);
    out.write(challenge.data(),static_cast<std::streamsize>(challenge.size()));out.close();
    if(!out)throw std::runtime_error("cannot write health receipt");
    return true;
}

void UpdateManager(){
    rmlui::ModSettingsSnapshot snapshot;
#ifdef _WIN32
    snapshot.managerAvailable=!launcher::windows::ConfiguredManager().empty();
#endif
    try {
        const auto state=Json::parse(DevRequest(R"({"op":"status"})"));
        if(!state.contains("error") && state.value("active",false)){
            snapshot.runtimeKnown=true;snapshot.activeLock=state.at("lockSha256").get<std::string>();
            for(const auto& [id,_]:state.at("loaded").items()){
                const auto observed=[&](const char* kind){
                    if(!state.contains("observed"))return false;
                    const auto& ids=state.at("observed").at(kind);
                    return std::find(ids.begin(),ids.end(),id)!=ids.end();
                };
                if(observed("committed"))snapshot.entries.push_back({id,"active",portable::i18n::Tr("vkmod.bridge.settled")});
                else if(observed("resources"))snapshot.entries.push_back({id,"loaded",portable::i18n::Tr("vkmod.bridge.resources")});
                else if(state.contains("observed"))
                    snapshot.entries.push_back({id,"not_hit",portable::i18n::Tr("vkmod.bridge.no_hit")});
                else snapshot.entries.push_back({id,"loaded",portable::i18n::Tr("vkmod.bridge.unknown")});
            }
        }
    } catch(const std::exception&) { /* Unknown is safer than a planned lock. */ }
    rmlui::SetModSettingsSnapshot(std::move(snapshot));
#ifdef _WIN32
    if(rmlui::TakeModManagerRequest() && !launcher::windows::OpenManager())
        throw std::runtime_error("offline manager could not be opened");
#endif
}
}
