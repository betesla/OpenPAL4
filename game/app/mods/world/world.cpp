#include "world.h"
#include "mods.h"
#ifdef __ANDROID__
#include "../slot_storage.h"
#endif
#include "../../../../shared/saves/layer_archive.h"
#include <array>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <random>

namespace {
using namespace pal4::mods;
using namespace pal4::portable;
namespace fs=std::filesystem;

void check(bool ok,const char* code) {
    if (!ok) fail(code,"","world","Independent world request rejected");
}
std::string token() {
    std::random_device random;
    return sha256(std::to_string(random())+":"+std::to_string(random())+":"+std::to_string(random()));
}
std::string text(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()),bytes.size()};
}
std::vector<std::byte> read_slot(const fs::path& path) {
    const auto length=fs::file_size(path);
    check(length && length<=kMaxLayerArchive,"world.saveSize");
    std::vector<std::byte> raw(static_cast<std::size_t>(length));
    std::ifstream file(path,std::ios::binary);
    file.read(reinterpret_cast<char*>(raw.data()),static_cast<std::streamsize>(length));
    check(file.good() && file.peek()==std::char_traits<char>::eof(),"world.read");
    return raw;
}
void publish(const fs::path& slot,const std::vector<std::byte>& raw,const std::string& expected) {
    fs::create_directories(slot.parent_path());
    check(fs::canonical(slot.parent_path())==slot.parent_path() && !fs::is_symlink(slot),"world.private");
    const auto temp=slot.parent_path()/(token()+".stage");
    try {
        std::ofstream file;
        file.exceptions(std::ios::failbit|std::ios::badbit);
        file.open(temp,std::ios::binary);
        file.write(reinterpret_cast<const char*>(raw.data()),static_cast<std::streamsize>(raw.size()));
        file.close();
        check(read_slot(temp)==raw,"world.write");
        // Never overwrite an unseen slot, or one replaced since our last load/save.
        check(fs::exists(slot)?(!expected.empty() && sha256(text(read_slot(slot)))==expected):expected.empty(),
              "world.slotChanged");
        fs::rename(temp,slot);
    } catch (...) {
        std::error_code ec;
        fs::remove(temp,ec);
        throw;
    }
}
int call(Runtime& vm,const std::string& id,const char* method,int arg=0) {
    return vm.call(id,method,arg).at("result").get<int>();
}
int state_value(const Json& object) {
    const auto& state=object.at("state");
    check(state.is_number_integer() && state>=INT32_MIN && state<=INT32_MAX,"world.state");
    return state.get<int>();
}

class Session {
    std::unique_ptr<Runtime> vm=std::make_unique<Runtime>(make_guest);
    fs::path slot;
    std::string base,author,lock,slotHash;
    Json map;
    std::map<std::string,std::string> journals;
    SaveLayers history;

    Json inspect(Runtime& current) const {
        auto tiles=map.at("tiles").get<std::vector<std::string>>();
        const auto width=tiles.front().size();
        int cell=0;
        for (auto& row:tiles) {
            for (char& c:row) {
                const int overlay=call(current,base,"tile",cell++);
                if (overlay) {
                    check(overlay>0 && overlay<128 && std::strchr("#.*MG",overlay),"world.tile");
                    c=static_cast<char>(overlay);
                }
            }
        }
        const auto field=[&](int n){return call(current,base,"field",n);};
        const int x=field(0),y=field(1),hp=field(2),enemy=field(3),light=field(4),mode=field(5),message=field(6);
        constexpr std::array modes{"map","battle","won","lost"};
        check(x>=0 && y>=0 && static_cast<size_t>(x)<width && static_cast<size_t>(y)<tiles.size()
              && hp>=0 && hp<=9999 && enemy>=0 && enemy<=9999 && (light==0 || light==1)
              && mode>=0 && mode<4 && message>=0 && static_cast<size_t>(message)<map.at("messages").size(),
              "world.view");
        Json layers=Json::object();
        for (const auto& [id,key]:journals) layers[id]=call(current,id,"capture");
        return {{"world",base},{"lock",lock},{"layers",layers.size()},{"journal",layers},
                {"view",{{"title",map.at("title")},{"tiles",tiles},{"x",x},{"y",y},{"mode",modes[mode]},
                         {"hp",hp},{"enemyHp",enemy},{"light",light},{"message",map.at("messages").at(message)}}}};
    }

    void save() {
        auto next=history;
        next.world=base;
        next.lock=lock;
        if (next.lineage.empty()) next.lineage=token();
        next.parent=next.snapshot;
        next.snapshot=token();
        const auto state=Json{{"format",1},{"author",author},{"state",call(*vm,base,"capture")}}.dump();
        for (const auto& [id,key]:journals) {
            std::erase_if(next.layers,[&](const SaveLayer& layer){return layer.package==id && layer.author==key;});
            auto& layer=next.layers.emplace_back();
            layer.package=id;
            layer.author=key;
            layer.baseline=next.snapshot;
            layer.dependencies={base};
            const auto body=Json{{"state",call(*vm,id,"capture")}}.dump();
            const auto bytes=std::as_bytes(std::span(body));
            layer.payload.assign(bytes.begin(),bytes.end());
        }
        const auto raw=EncodeLayerArchive(next,std::as_bytes(std::span(state)));
        auto digest=sha256(text(raw));
        publish(slot,raw,slotHash);
        history=std::move(next);
        slotHash=std::move(digest);
    }

    Json load() {
        check(fs::is_regular_file(slot) && fs::canonical(slot)==slot,"world.missing");
        const auto raw=read_slot(slot);
        auto archive=DecodeLayerArchive(raw);
        check(archive.layered && archive.state.world==base,"world.mismatch");
        const auto body=parse_json(text(archive.base),"base");
        check(body.at("format")==1 && body.at("author")==author,"world.signer");
        auto candidate=vm->fork_active();
        check(call(*candidate,base,"startWorld",1)==1,"world.version");
        check(call(*candidate,base,"restore",state_value(body))==1,"world.restore");
        for (const auto& layer:archive.state.layers) {
            const auto found=journals.find(layer.package);
            if (found==journals.end() || found->second!=layer.author) continue; // opaque, preserved
            check(layer.schema==1 && layer.dependencies==std::vector<std::string>{base},"world.schema");
            check(call(*candidate,layer.package,"restore",state_value(parse_json(text(layer.payload),"layer")))==1,
                  "world.layer");
        }
        auto result=inspect(*candidate);
        slotHash=sha256(text(raw));
        history=std::move(archive.state);
        vm=std::move(candidate);
        return result;
    }
public:
    explicit Session(const std::string& path) {
        check(path.find('\0')==std::string::npos,"world.root");
        const auto input=fs::path(std::u8string(path.begin(),path.end()));
        check(input.is_absolute(),"world.root");
        const auto root=fs::canonical(input);
        slot=root/"saves"/"world.dat";
        const auto files=std::make_shared<const Library>(discover(root/"library",read_json(root/"trust.json")));
        auto lockFile=root/"profile.lock";
        fs::path store;
#ifdef _WIN32
        const auto managed=_wgetenv(L"PAL4_ENGINE_LOCK");
        if(managed){
            const auto branch=root.parent_path();
            lockFile=branch/"profile.lock";
            check(root.filename()=="mod-root" && fs::path(managed)==lockFile &&
                  fs::is_regular_file(fs::symlink_status(lockFile)),"world.lockPath");
            const auto saves=branch/"user"/"save";
            check(fs::is_directory(saves) && fs::canonical(saves)==saves,"world.private");
            slot=saves/"world.dat";
            if(const auto path=_wgetenv(L"PAL4_MOD_STORE"))store=fs::path(path);
        }
#endif
#ifdef __ANDROID__
        if(fs::exists(root/"lock.json"))lockFile=root/"lock.json";
        const auto storage=SlotStorage::current(root);
        if(storage)store=storage->store;
#endif
        const auto status=vm->activate(files,read_json(root/"profile.json"),"world.open",read_json(lockFile),store);
        const auto& config=status.at("lock");
#ifdef _WIN32
        if(managed){
            const auto digest=std::getenv("PAL4_ENGINE_LOCK_SHA256");
            check(digest && status.at("lockSha256")==digest && config==read_json(lockFile),"world.lockMismatch");
        }
#endif
        base=config.at("base").get<std::string>();
#ifdef __ANDROID__
        if(storage){
            slot=storage->user/"world.dat";
        }else if(lockFile.filename()=="lock.json"){
            // The launcher atomically replaces live/, never its sibling slots.
            const auto saves=root.parent_path()/"world-saves";
            check(!fs::is_symlink(saves) && !fs::is_symlink(saves/base),"world.private");
            slot=saves/base/"world.dat";
        }
#endif
        author=files->at(base).verified_signer;
        lock=status.at("lockSha256").get<std::string>();
        const auto& providers=config.at("providers");
        check(providers.value("world.grid",Json::array())==Json::array({base}) &&
              matches(files->at(base).manifest.at("provides").at("world.grid").at("version").get<std::string>(),
                      "^1.0.0"),"world.provider");
        if (providers.contains("world.journal")) {
            for (const auto& item:providers.at("world.journal")) {
                auto id=item.get<std::string>();
                check(id!=base && matches(files->at(id).manifest.at("provides").at("world.journal")
                      .at("version").get<std::string>(),"^1.0.0"),"world.journal");
                journals.emplace(id,files->at(id).verified_signer);
            }
        }
        const auto resource=vm->signed_text("world/grid");
        check(!resource.is_null() && resource.at("handle").at("source")==base,"world.resource");
        map=parse_json(resource.at("text").get<std::string>(),"world/grid");
        const auto& rows=map.at("tiles");
        const auto& messages=map.at("messages");
        check(map.at("format")==1 && map.at("title").get<std::string>().size()<=128 &&
              rows.is_array() && !rows.empty() && rows.size()<=16 && messages.is_array() &&
              !messages.empty() && messages.size()<=256,"world.map");
        const auto width=rows.front().get<std::string>().size();
        for (const auto& row:rows) {
            const auto s=row.get<std::string>();
            check(width && width<=32 && s.size()==width && s.find_first_not_of("#.*MG")==s.npos,"world.grid");
        }
        for (const auto& line:messages) check(line.get<std::string>().size()<=512,"world.message");
        check(call(*vm,base,"startWorld",1)==1,"world.version");
    }

    Json run(const Json& request) {
        const auto op=request.at("op").get<std::string>();
        if (op=="load") return load();
        if (op=="status") return inspect(*vm);
        if (op=="save") {
            auto result=inspect(*vm);
            save();
            return result;
        }
        int command=0;
        if (op=="move") {
            static const std::map<std::string,int> directions{{"east",1},{"west",2},{"north",3},{"south",4}};
            const auto it=directions.find(request.at("direction").get<std::string>());
            check(it!=directions.end(),"world.direction");
            command=it->second;
        } else if (op=="interact") command=5;
        else if (op=="attack") command=6;
        check(command!=0,"world.command");
        // The v1 world ABI has one explicit i32 snapshot per participant.
        // A throwing journal or invalid view never publishes a half-action.
        auto candidate=vm->fork_active();
        check(call(*candidate,base,"startWorld",1)==1 &&
              call(*candidate,base,"restore",call(*vm,base,"capture"))==1,"world.restore");
        const int event=call(*candidate,base,"command",command);
        for (const auto& [id,key]:journals) {
            check(call(*candidate,id,"restore",call(*vm,id,"capture"))==1,"world.layer");
            call(*candidate,id,"record",event);
        }
        auto result=inspect(*candidate);
        vm=std::move(candidate);
        return result;
    }
};
}

#ifdef _WIN32
#define WORLD_EXPORT __declspec(dllexport)
#else
#define WORLD_EXPORT __attribute__((visibility("default")))
#endif
extern "C" WORLD_EXPORT int pal4_world_v1(void** session,const char* request,char* response,
                                        std::size_t capacity) noexcept {
    using namespace pal4::mods;
    if (!session || !request || !response || capacity<65536) return 2;
    try {
        Json result;
        int rc=0;
        try {
            check(std::strlen(request)<=16384,"world.request");
            const auto msg=parse_json(request,"world");
            const auto op=msg.at("op").get<std::string>();
            auto* world=static_cast<Session*>(*session);
            Json data;
            if (op=="open") {
                check(!world,"world.open");
                auto next=std::make_unique<Session>(msg.at("root").get<std::string>());
                data=next->run({{"op","status"}});
                *session=next.release();
            } else if (op=="exit") {
                delete world;
                *session=nullptr;
                data={{"closed",true}};
            } else {
                check(world,"world.inactive");
                data=world->run(msg);
            }
            result={{"ok",true},{"data",std::move(data)}};
        } catch (const ModError& e) {
            rc=1;
            result={{"ok",false},{"error",{{"code",e.diagnostic.at("code")},{"message","World operation rejected"}}}};
        } catch (const std::exception&) {
            rc=1;
            result={{"ok",false},{"error",{{"code","world.invalid"},{"message","Invalid input, file or save"}}}};
        }
        const auto wire=result.dump();
        if (wire.size()>=capacity) throw std::runtime_error("world.response");
        std::memcpy(response,wire.c_str(),wire.size()+1);
        return rc;
    } catch (...) {
        constexpr char error[]=R"({"ok":false,"error":{"code":"world.failure","message":"World request failed"}})";
        std::memcpy(response,error,sizeof(error));
        return 1;
    }
}
