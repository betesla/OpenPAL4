#include "dev_frame.h"
#include "render/vulkan/directional_frame.h"
#include "dev_provider.h"
#include "mod_runtime.h"
#include "core/saves/isolated_profile.h"
#include "dev_observation.h"
#include "core/session/presented_camera.h"

#include <SDL_events.h>
#ifdef PAL4_ANDROID_MODS
#include <SDL_system.h>
#include <jni.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <nlohmann/json.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace pal4::mods::preview {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
using Clock = std::chrono::system_clock;
#ifdef PAL4_ANDROID_MODS
// Fixed leaves under the already opted-in private preview. Never follow a
// marker, inbox or output symlink, including one swapped after the stat.
struct Fd {
    int value;
    ~Fd(){ if(value>=0)::close(value); }
};
int privateDir(const fs::path& dir){
    std::error_code ec;
    if(fs::canonical(dir,ec)!=dir || ec)return -1;
    return ::open(dir.c_str(),O_RDONLY|O_CLOEXEC|O_DIRECTORY|O_NOFOLLOW);
}
bool privateJson(const fs::path& dir,const char* leaf,std::size_t limit,bool consume,Json& result,std::size_t& size) {
    Fd root{privateDir(dir)};
    if(root.value<0)return false;
    Fd input{::openat(root.value,leaf,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW)};
    struct stat st{};
    if(input.value<0 || ::fstat(input.value,&st) || !S_ISREG(st.st_mode) || st.st_nlink!=1 ||
       st.st_size<0 || static_cast<std::size_t>(st.st_size)>limit)return false;
    size=static_cast<std::size_t>(st.st_size);
    std::string bytes(size,'\0');
    for(std::size_t offset=0;offset<size;){
        const auto got=::read(input.value,bytes.data()+offset,size-offset);
        if(got<=0)return false;
        offset+=got;
    }
    if(consume && ::unlinkat(root.value,leaf,0)!=0)return false;
    try {
        result=Json::parse(bytes,[](int depth,Json::parse_event_t,Json&){
            if(depth>24)throw std::invalid_argument("preview.depth");
            return true;
        },false);
    }catch(...){result=nullptr;}
    return true;
}
void privateReceipt(const fs::path& dir,const std::string& data){
    Fd root{privateDir(dir)};
    if(root.value<0)throw std::runtime_error("Missing private preview");
    ::unlinkat(root.value,"reply.tmp",0);
    Fd out{::openat(root.value,"reply.tmp",O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600)};
    if(out.value<0)throw std::runtime_error("Cannot open VK preview receipt");
    for(std::size_t offset=0;offset<data.size();){
        auto n=::write(out.value,data.data()+offset,data.size()-offset);
        if(n<=0)throw std::runtime_error("Cannot write VK preview receipt");
        offset+=n;
    }
    if(::renameat(root.value,"reply.tmp",root.value,"reply.json"))
        throw std::runtime_error("Cannot publish VK preview receipt");
}
#endif
long long micros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}

struct Preview {
    fs::path dir;
    Json command, scene, visual, conditions;
    std::chrono::steady_clock::time_point deadline{};
    unsigned unavailable{};
    bool observing{};
#ifdef PAL4_ANDROID_MODS
    bool signedPost{},signedCode{};
#endif
    bool paused{}, reset{}, started{}, waiting{}, fresh{};
    unsigned serial{}, frame{}, local{}, steps{}, remaining{}, target{};
    double elapsed{};
    long long reached{};
    std::string capture;
    void reply(Json data) {
        data["frame"] = frame;
        data["sceneFrame"] = local;
        data["sceneSerial"] = serial;
        data["steps"] = steps;
        data["seconds"] = elapsed;
        data["scene"] = scene;
        data["paused"] = paused;
        data["capture"] = capture;
        data["unavailable"] = unavailable;
        if(!capture.empty() && !visual.is_null())data["visual"]=visual;
        data["id"] = command.at("id");
        if (reached) data["eventUs"] = reached;
#ifdef PAL4_ANDROID_MODS
        privateReceipt(dir,data.dump(-1,' ',false,Json::error_handler_t::replace));
#else
        std::ofstream out(dir / "reply.tmp", std::ios::binary);
        out << data.dump(-1,' ',false,Json::error_handler_t::replace);
        out.close();
        if (!out) throw std::runtime_error("Cannot write VK preview receipt");
        fs::rename(dir / "reply.tmp",dir / "reply.json");
#endif
        command = nullptr;
        observing=false;
        unavailable=0;
        reached = 0;
    }
    void error(const char* code, const char* message) {
        reply({{"error",{{"code",code},{"message",message}}}});
    }
    Json bridge(const Json& q) {
#ifdef PAL4_ANDROID_MODS
        (void)q;return Json::object(); // No bridge or mutation on this endpoint.
#else
        return Json::parse(DevRequest(q.dump()));
#endif
    }
    void observe(){
        conditions=command.value("when",Json::object());
        const auto timeout=command.value("timeoutMs",Json(30000));
        const Json allowed={{"world",""},{"name",""},{"story",0},{"script",""},{"state",0},{"ready",true},
                            {"waiting",true},{"waitKind",""},{"hud",true},{"map",true},{"flying",true},
                            {"destination",0},{"panels",true},{"camera",true}};
        if(!conditions.is_object() || !timeout.is_number_integer() || timeout<1 || timeout>90000){
            error("preview.condition","Expected conditions and timeoutMs from 1 through 90000");return;
        }
        for(const auto& [k,v]:conditions.items()){
            if(!allowed.contains(k) || (allowed[k].type()!=v.type() &&
                !(allowed[k].is_number_integer() && v.is_number_integer()))){
                error("preview.condition","Unknown condition or wrong value type");return;
            }
        }
        deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(timeout.get<int>());
        observing=true;paused=fresh=false;
    }
    bool expired() {
        if(!observing || std::chrono::steady_clock::now()<deadline)return false;
#ifndef PAL4_ANDROID_MODS
        paused=true;
#endif
        error("preview.timeout","No matching presentation before the deadline");return true;
    }
    void begin() {
        const auto& id = command.at("runId");
        auto state = bridge({{"op","beginReplay"},{"runId",id}});
        if (state.contains("error")) { paused = true; reply(state); return; }
        std::cerr << "vk-dev run=" << id.get<std::string>() << std::endl;
        target = command.at("hits").get<unsigned>();
        paused = fresh = false;
    }
};
Preview p;
#ifdef PAL4_ANDROID_MODS
bool debuggable(){
    auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if(!env || env->PushLocalFrame(8)!=JNI_OK)return false;
    auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
    auto cls=activity?env->GetObjectClass(activity):nullptr;
    auto get=cls?env->GetMethodID(cls,"getApplicationInfo","()Landroid/content/pm/ApplicationInfo;"):nullptr;
    auto info=get?env->CallObjectMethod(activity,get):nullptr;
    auto type=info && !env->ExceptionCheck()?env->GetObjectClass(info):nullptr;
    auto field=type?env->GetFieldID(type,"flags","I"):nullptr;
    const int flags=field?env->GetIntField(info,field):0;
    if(env->ExceptionCheck())env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    return (flags&2)!=0; // ApplicationInfo.FLAG_DEBUGGABLE
}
bool signedMarker(const fs::path& dir,const char* grant) {
    Json marker;std::size_t size{};
    return privateJson(dir,"preview.json",8192,false,marker,size) && marker.is_object() &&
           marker.contains(grant) && marker.at(grant)==true;
}
void androidRequest(const portable::ChapterHost& h,bool ready){
    if(!p.command.is_null())return;
    const auto path=p.dir/"command.json";
    std::error_code ec;
    if(!fs::is_regular_file(fs::symlink_status(path,ec)))return;
    Json request;std::size_t size{};
    if(!privateJson(p.dir,"command.json",8192+((p.signedCode || p.signedPost)?(2u<<20):0),true,request,size))return;
    p.command={{"id","invalid"}};
    if(request.is_object() && request.contains("id") && request["id"].is_string() &&
       request["id"].get_ref<const std::string&>().size()<=128)p.command=std::move(request);
    const auto op=p.command.contains("op") && p.command.at("op").is_string() ?
        p.command.at("op").get<std::string>():std::string{};
    const bool code=p.signedCode && (op=="code.plan" || op=="code.apply" || op=="code.status");
    const bool post=p.signedPost && (op=="post.plan" || op=="post.apply" || op=="post.status");
    if((code || post) && signedMarker(p.dir,code?"signedCodeReload":"signedPostReload")){
        p.capture.clear();p.visual=nullptr;
        p.scene=ReadScene(h,ready);
        const bool status=op=="post.status" || op=="code.status";
        if(!status && (!ready || p.scene.at("waiting").get<bool>())){
            p.error("script.waiting","Wait for the field safe point");return;
        }
        if(p.command.size()!=(status?2u:5u) || (!status &&
           (!p.command.contains("expectedGeneration") || !p.command.contains("expectedLock") ||
            !p.command.contains("archive") || !p.command["archive"].is_string()))){
            p.error("request.invalid","Expected a bounded signed preview request");return;
        }
        // Do not route arbitrary ops or user-controlled paths to the host.
        auto result=Json::parse(DevRequest(p.command.dump()));
        p.reply(std::move(result));return;
    }
    if(size>8192 || !p.command.contains("op") || p.command["op"]!="wait"){
        p.error("preview.readonly","Android supports read-only wait requests");return;
    }
    p.observe();
}
#endif
}

#if defined(PAL4_ANDROID_MODS) && defined(PAL4_ANDROID_MOD_RENDER)
bool SignedPostEnabled() noexcept { return p.signedPost; }
#endif

bool Start(const fs::path& saves, bool automated) {
#ifdef PAL4_ANDROID_MODS
    (void)saves;(void)automated;
    p=Preview{};
    if(!debuggable())return false;
    const auto* files=SDL_AndroidGetInternalStoragePath();
    if(!files)return false;
    const auto dir=fs::path(files)/"mods"/"preview";
    std::error_code ec;
    if(!fs::is_regular_file(fs::symlink_status(dir/"preview.json",ec)) || fs::canonical(dir,ec)!=dir)return false;
    p.signedCode=signedMarker(dir,"signedCodeReload");
#ifdef PAL4_ANDROID_MOD_RENDER
    p.signedPost=signedMarker(dir,"signedPostReload");
#endif
    p.dir=dir;p.started=true;
#else
    const auto* env = _wgetenv(L"PAL4_MOD_DEV");
    if (!env || !*env || !automated) return false;
    p.dir = fs::canonical(env);
    const auto expected=pal4::portable::SaveProfileRoot(p.dir/"private",SaveProfileKey());
    if (fs::canonical(saves) != expected || fs::canonical(expected) != expected ||
        !fs::is_regular_file(fs::symlink_status(p.dir/"preview.json")))
        throw std::runtime_error("VK preview requires its own private save root");
#endif
    ++p.serial;
    p.local = p.steps = p.target = p.remaining = 0;
    p.elapsed = 0;
    p.paused = p.waiting = p.observing = false;
#ifndef PAL4_ANDROID_MODS
    p.started=false;
#endif
    p.unavailable=0;
    p.capture.clear();
    return true;
}

Control Poll() {
    if (p.dir.empty()) return Control::advance;
    if(p.expired())return Control::wait;
    if (!p.started || !p.command.is_null()) return Control::advance;
    const auto inbox = p.dir/"command.json";
    if (fs::exists(inbox)) {
        // On Windows a name may be visible before the publisher has
        // released its rename handle. An unopened stream isn't empty JSON.
        std::ifstream in(inbox, std::ios::binary);
        if (!in) return p.paused ? Control::wait : Control::advance;
        auto request = Json::parse(in, nullptr, false);
        in.close();
        std::error_code ec;
        if (!fs::remove(inbox, ec)) return p.paused ? Control::wait : Control::advance;
        if (!request.is_object() || !request.contains("id") || !request["op"].is_string()) {
            p.command = {{"id","invalid"}};
            p.error("request.invalid","Malformed preview request");
            return p.paused ? Control::wait : Control::advance;
        }
        p.command = std::move(request);
        auto op = p.command.at("op").get<std::string>();
        if (op == "wait") {
            p.observe();
        } else if (op == "visual") {
            if(!p.paused || p.capture.empty())p.error("preview.stale","No paused presentation; wait for one first");
            else p.reply(p.bridge({{"op","progress"}}));
        } else if (op == "pause") {
            p.paused = true;
            p.reply(p.bridge({{"op","progress"}}));
        } else if (op == "step" || op == "resume") {
            // Exercise the player's actual shortcut, never the purchase API.
            // This queue exists only for an automated, private preview session.
            if (p.command.value("inspectOffer", false)) {
                SDL_Event event{};
                event.type = SDL_KEYDOWN;
                event.key.state = SDL_PRESSED;
                event.key.keysym.sym = SDLK_b;
                event.key.keysym.mod = KMOD_CTRL;
                if (SDL_PushEvent(&event) != 1) {
                    p.error("preview.input", "Cannot queue the bag shortcut");
                    return p.paused ? Control::wait : Control::advance;
                }
            }
            p.paused = p.fresh = false;
            p.remaining = op=="step" ? 1U : p.command.value("frames",0U);
            if (!p.remaining) p.reply(p.bridge({{"op","progress"}}));
        } else if (op == "replay" || op == "reset") {
            if (!p.paused) p.error("runtime.running","Pause the simulation first");
            else if (!p.fresh || op == "reset") {
                p.reset = true;
                return Control::reset;
            } else p.begin();
        } else if ((op == "apply" || op=="reload.plan") && p.waiting) {
            if(p.scene.value("flying",false)){
                p.command["tracksOnly"]=true;
                p.reply(p.bridge(p.command));
            }else p.error("script.waiting","Suspended script still owns this call; resume or restore the checkpoint");
        } else {
            p.reply(p.bridge(p.command));
        }
    }
    if (!p.paused) p.fresh = false;
    return p.paused ? Control::wait : Control::advance;
}

bool Sample(const portable::ChapterHost& h,bool ready,unsigned steps,double seconds) {
    pal4::vulkan::auditRequest={};
    if (p.dir.empty()) return false;
#ifdef PAL4_ANDROID_MODS
    androidRequest(h,ready);
#endif
    ++p.frame;
    ++p.local;
    p.steps += steps;
    p.elapsed += seconds;
    p.capture.clear();p.visual=nullptr;
    portable::presentedCamera={};
#ifdef PAL4_ANDROID_MODS
    if(!p.observing)return false;
#endif
    p.scene=ReadScene(h,ready);
    p.waiting=p.scene.at("waiting").get<bool>();
    auto request=[](){portable::presentedCamera.armed=true; pal4::vulkan::auditRequest={p.serial,p.frame}; return true;};
    if(p.expired())return false;
    if(p.observing){
        for(const auto& [key,value]:p.conditions.items()){
            if(key=="panels" || key=="camera")continue;
            if(!p.scene.contains(key) || p.scene[key]!=value)return false;
        }
        return request();
    }
    if (!p.started) return ready && p.scene["state"]==1 && !p.waiting && request();
    if (p.remaining && !--p.remaining) return request();
    if (p.target) {
        const auto state = p.bridge({{"op","progress"}});
        if (state.at("hits").get<unsigned>() >= p.target && !state.at("pinned").get<bool>()) {
            if(!p.reached)p.reached = micros();
            return request();
        }
    }
    return false;
}

std::filesystem::path CapturePath() {
#ifdef PAL4_ANDROID_MODS
    p.capture="observation.bmp";
#else
    p.capture = "frame-" + std::to_string(p.frame) + ".bmp";
#endif
    return p.dir / p.capture;
}
void Unavailable(){
    p.capture.clear();++p.unavailable;
    if(!p.observing && p.started && !p.target)p.remaining=1;
}
void Presented(const portable::ChapterHost& h,const sdl_game::ModUi& ui,Rml::Context& ctx,int width,int height) {
    p.visual=ReadVisual(h,ui,ctx,width,height);
    if(p.observing){
        const bool panels=!p.visual.at("controls").empty();
        const bool camera=!p.visual.at("camera").is_null();
        if(p.conditions.value("panels",panels)!=panels || p.conditions.value("camera",camera)!=camera){
            std::error_code ec;fs::remove(p.dir/p.capture,ec);p.capture.clear();p.visual=nullptr;return;
        }
    }
#ifdef PAL4_ANDROID_MODS
    p.reply(Json::object());
#else
    const bool initial = !p.started;
    p.fresh = initial;
    p.paused = p.started = true;
    p.target = 0;
    if (!p.command.is_null()) {
        if (initial && p.command.at("op") == "replay") p.begin();
        else if (initial) p.reply(p.bridge({{"op","endReplay"}}));
        else p.reply(p.bridge({{"op","progress"}}));
    }
#endif
}
bool TakeReset() { return std::exchange(p.reset,false); }
}
