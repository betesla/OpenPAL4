#include "combat_bridge.h"
#include "core/mods/post_reload.h"
#include "mods.h"
#include "streams.h"
#include "app/mods/wardrobe_session.h"
#include "app/mods/wardrobe_selection.h"
#include "app/mods/live_settings_store.h"
#ifdef __ANDROID__
#include "slot_storage.h"
#endif

#include <cstdio>
#include <chrono>
#include <cstring>
#include <fstream>
#include <set>

namespace pal4::mods {
namespace {
namespace fs = std::filesystem;

fs::path path_option(const Json& options, const char* key) {
    const auto& bytes = options.at(key).get_ref<const std::string&>();
    return fs::path(std::u8string(bytes.begin(),bytes.end()));
}

class Session {
    fs::path root_;
    fs::path store_root_, store_;
    Runtime runtime_;
    PostBindingV1 post_{};
    std::unique_ptr<Runtime> replay_;
    std::ofstream log_;
    Json steps_;
    std::uint64_t action_{}, hit_{}, step_{};
    std::uint64_t observed_{};
    Json shadowContracts_;
    Json liveRevisions_=Json::object();
    std::set<std::string> committed_,attempts_,resources_;
    void reset_observations() {
        if(observed_==runtime_.generation())return;
        observed_=runtime_.generation();
        shadowContracts_=nullptr;
        committed_.clear();attempts_.clear();resources_.clear();
    }
    bool pinned_{}, developer_control_{};
    std::string last_request_, run_id_, reply_, actor_reply_;
    std::string wardrobe_revision_;
    bool wardrobe_reading_{};
    std::string componentOwner_,pendingActor_;
    std::uint64_t wardrobeGeneration_{};
    Json wardrobeComponents() const {
        const auto selected=runtime_.signed_text("wardrobe/entry");
        if(selected.is_null())return nullptr;
        return Json::parse(selected.at("text").get_ref<const std::string&>()).value("components",Json::object());
    }
    Json wardrobe_actors_=Json::array();
    std::unique_ptr<wardrobe::Session> wardrobe_;
    std::unique_ptr<wardrobe::SelectionTransaction> wardrobeSelection_;

    Runtime& execution() { return replay_ ? *replay_ : runtime_; }

    void refresh_replay() {
        // A successful apply retains this run's ID and counters. Never use
        // the old fork or the live gameplay VM to execute the updated replay.
        if (replay_ && replay_->generation() != runtime_.generation())
            replay_ = runtime_.fork_active();
    }

    void record(Json row) {
        if (!log_.is_open()) return;
        row["action"] = action_;
        row["generation"] = runtime_.generation();
        if (!run_id_.empty()) row["runId"] = run_id_;
        log_ << row.dump(-1,' ',false,Json::error_handler_t::replace) << std::endl;
    }
    Json stage(const fs::path& root, const Json& profile, const std::string& id, Runtime* preview=nullptr, bool tracksOnly=false) {
        auto& target=preview?*preview:runtime_;
        const auto trust = read_json(root / "trust.json");
        auto library = std::make_shared<Library>(discover(root / "library", trust));
        if(tracksOnly){
            const auto status=target.status();
            const auto& previous=status.at("lock");
            const auto next=resolve(catalog(*library),profile,previous);
            auto persistent=[&](Json state){
                const auto& resources=state.at("resources");
                std::set<std::string> tracks,other;
                for(const auto& [key,owner]:resources.items()){
                    const bool view=key=="travel/presentation" || key.starts_with("camera/layer/") ||
                                    key.starts_with("outfit/layer/");
                    (view?tracks:other).insert(owner.get<std::string>());
                }
                std::erase_if(tracks,[&](const auto& id){if(other.contains(id))return true;
                    const auto& loaded=status.at("loaded");
                    if(loaded.contains(id) && !loaded.at(id).at("modules").empty())return true;
                    if(!library->contains(id))return false;
                    const auto& m=library->at(id).manifest;
                    return m.contains("entry") || m.contains("wasm");});
                for(const auto& id:tracks){
                    state["packages"].erase(id);
                    state["settings"].erase(id);
                }
                auto& order=state.at("order").get_ref<Json::array_t&>();
                std::erase_if(order,[&](const Json& id){return tracks.contains(id.get<std::string>());});
                auto& map=state.at("resources").get_ref<Json::object_t&>();
                std::erase_if(map,[&](const auto& item){return tracks.contains(item.second.template get<std::string>());});
                return state;
            };
            if(persistent(previous)!=persistent(next))
                fail("script.waiting","","resources","Only isolated presentation tracks may change in flight");
        }
#ifdef __ANDROID__
        if (developer_control_) {
            const auto slot=SlotStorage::current(root);
            return target.activate_checked(std::move(library),profile,id,read_json(root / "lock.json"),
                                     slot?slot->store:root.parent_path() / "store",post_,preview!=nullptr);
        }
#endif
        const auto store=!store_.empty() && root==store_root_ ? store_ : root.parent_path() / "store";
        return target.activate_checked(std::move(library),profile,id,nullptr,store,post_,preview!=nullptr);
    }
    void update(const Json& request) {
        try {
            const auto id = request.at("id").get<std::string>();
            if(live_settings::present(root_/"live-settings.json"))
                fail("live.pending","","settings","Merge pending game settings before changing the runtime generation");
            stage(root_,request.at("profile"),id);
            record({{"event","accepted"},{"id",id}});
        } catch (const ModError& e) {
            reject(e.diagnostic);
        } catch (const std::exception& e) {
            reject({{"code","update.invalid"},{"message",e.what()}});
        }
    }
    void reject(const Json& reason) {
        std::fprintf(stderr,"[combat.mod] rejected: %s\n",reason.dump().c_str());
        record({{"event","rejected"},{"error",reason}});
    }
    // A request is a complete profile published by atomic rename, never a
    // partial patch of the live VMs. A malformed request cannot cancel a hit.
    void poll() {
        try {
            const auto file = root_ / "request.json";
            if (!fs::exists(file)) return;
            auto request = read_json(file);
            const auto token = request.dump();
            if (token != last_request_) {
                update(request);
                last_request_ = token;
            }
        } catch (const std::exception& e) {
            reject({{"code","request.invalid"},{"message",e.what()}});
        }
    }
    Json progress() const {
        return {{"generation",runtime_.generation()},{"hits",hit_},{"runId",run_id_},
                {"action",action_},{"pinned",pinned_}};
    }
    Json status() {
        reset_observations();
        auto result = runtime_.status();
        result["observed"]={{"committed",committed_},{"resources",resources_}};
        result["liveRevisions"]=liveRevisions_;
        result.update(progress());
        result["replay"] = bool(replay_);
        return result;
    }
    Json dispatch(const Json& request) {
        const auto op = request.at("op").get<std::string>();
        if(op=="actor.originalShadow") {
            const auto model=wardrobe::modelKey(request.at("model").get<std::string>());
            if(wardrobe_reading_ && wardrobe_){
                const auto chosen=wardrobe_->originalShadow(model);
                if(!chosen.is_null())return {{"contract",chosen}};
                // A selected wardrobe body must not inherit a competitor's shadow.
                if(wardrobe_->actor(model+"/"+model+".dff")) {
                    if(!wardrobe_->actor(model+"/"+model+"_shadow.dff"))
                        throw std::runtime_error("Selected wardrobe body lacks signed original shadow declaration");
                    return {{"contract",nullptr}};
                }
            }
            // Only the frozen lock is generation-stable; preview choices above are live.
            reset_observations();
            if(shadowContracts_.is_null())
                shadowContracts_=runtime_.status().at("lock").value("actorOriginalShadow",Json::object());
            if(shadowContracts_.contains(model))
                return {{"contract",shadowContracts_.at(model)}};
            return {{"contract",nullptr}};
        }
        if(op=="live.settings.read" || op=="live.settings.write") {
#ifdef __ANDROID__
            if(root_.filename()!="live")fail("live.readonly","","settings","Read-only trial snapshot has no writable settings channel");
#endif
            if(replay_ || pinned_)fail("live.unavailable","","settings","Live settings unavailable during a pinned action or replay");
            const auto owner=request.at("owner").get<std::string>();
            const auto current=runtime_.status();const auto& lock=current.at("lock");
            if(!lock.at("packages").contains(owner))fail("live.owner",owner,"owner","Owner is not active");
            if(!runtime_.supports_live_settings(owner))fail("live.unavailable",owner,"settings","Guest has no live settings adapter");
            const auto path=root_/"live-settings.json";
            if(op=="live.settings.read" && !live_settings::present(path))
                return {{"revision",nullptr},{"values",lock.at("settings").value(owner,Json::object())}};
            const auto library=runtime_.library();
            if(!library)fail("live.unavailable",owner,"settings","No verified active library");
            const auto profile=read_json(root_/"profile.json");
            const auto result=op=="live.settings.read"
                ?live_settings::snapshot(root_,*library,lock,profile,owner)
                :live_settings::change(root_,*library,lock,profile,owner,request.at("expectedRevision"),request.at("edits"));
            runtime_.update_live_settings(owner,result.at("values"));
            liveRevisions_[owner]=result.at("revision");
            return result;
        }
        if(op=="wardrobe.panel.root") {
            const auto bytes=root_.u8string();return {{"root",std::string(bytes.begin(),bytes.end())}};
        }
        if(op=="wardrobe.panel.action") {
            const auto action=request.at("action").get<std::string>();
            // Closing an empty browser must not require a writer directory,
            // or reopen the modal because there is no transaction to cancel.
            if(action=="close" && !wardrobeSelection_)return {{"revision",""},{"previewing",false}};
            if(!wardrobeSelection_)wardrobeSelection_=std::make_unique<wardrobe::SelectionTransaction>(root_);
            if(action=="preview" || action=="layer" || action=="remove") {
                wardrobeSelection_->SetComponents(wardrobeComponents());
                wardrobe::PanelEvent event;
                event.action=action=="layer"?wardrobe::PanelAction::layer:action=="remove"?wardrobe::PanelAction::remove_part:wardrobe::PanelAction::try_on;
                event.revision=request.at("revision").get<std::string>();const auto& c=request.at("candidate");
                event.candidate={c.at("package").get<std::string>(),c.at("actor").get<std::string>(),
                    c.at("digest").get<std::string>(),c.at("signer").get<std::string>(),c.at("keys").get<std::vector<std::string>>()};
                if(!pendingActor_.empty() && pendingActor_!=event.candidate.actor)
                    throw std::runtime_error("Previous wardrobe preview is still loading");
                wardrobeSelection_->Handle(event);
                pendingActor_=action=="preview"?std::string{}:event.candidate.actor;
            } else if(action=="save"){
                if(!pendingActor_.empty())throw std::runtime_error("Wardrobe preview is still loading");
                wardrobeSelection_->Save();
            }
            else if(action=="restore")wardrobeSelection_->Restore();
            else if(action=="close")wardrobeSelection_->Close();
            else throw std::invalid_argument("Invalid wardrobe panel action");
            if(!wardrobeSelection_->Previewing())pendingActor_.clear();
            return {{"revision",wardrobeSelection_->Revision()},{"previewing",wardrobeSelection_->Previewing()}};
        }
        if(op=="wardrobe.probe"){
            wardrobe_reading_=false;componentOwner_.clear();
            try { reload_wardrobe(); }
            catch(...){
                if(!pendingActor_.empty() && wardrobeSelection_){wardrobeSelection_->Cancel();pendingActor_.clear();}
                throw;
            }
            return {{"revision",wardrobe_revision_},{"actors",wardrobe_actors_},{"pending",pendingActor_},{"policyGeneration",wardrobeGeneration_},{"components",wardrobe_?wardrobe_->plans():Json::object()}};
        }
        if(op=="wardrobe.checked"){
            if(!wardrobeSelection_ || !wardrobeSelection_->Previewing() || pendingActor_.empty() ||
                request.at("revision")!=wardrobeSelection_->Revision() || request.at("revision")!=wardrobe_revision_)
                throw std::runtime_error("Stale wardrobe preview result");
            if(!request.at("ok").get<bool>())wardrobeSelection_->Cancel();
            pendingActor_.clear();
            return {{"revision",wardrobeSelection_->Revision()}};
        }
        if(op=="wardrobe.read"){
            wardrobe_reading_=request.at("active").get<bool>();
            componentOwner_=wardrobe_reading_?request.value("component",std::string{}):std::string{};
            return {{"revision",wardrobe_revision_}};
        }
        if (op == "progress") return progress();
        if (op == "status") return status();
        if (op=="scope.emit" || op=="scope.inspect" || op=="trace.inspect" || op=="capabilities.inspect" || op=="engine.list" || op=="engine.call" || op=="ui.action" || op=="service.call" ||
            op=="service.batch" || op=="service.describe" || op=="service.json") {
            refresh_replay();
            return execution().engine_request(request);
        }
        if (op == "signedText") {
            reset_observations();
            auto content=runtime_.signed_text(request.at("key").get<std::string>());
            if(!content.is_null())resources_.insert(content.at("handle").at("source").get<std::string>());
            return content;
        }
        if (op == "probe") {
            const auto& input = request.at("input");
            if (!input.is_object()) fail("request.invalid","","input","Snapshot object required");
            return runtime_.fork_active()->physical(input);
        }
        if (pinned_) fail("action.busy","",op,"Wait for the current combat action to finish");
#ifdef __ANDROID__
        const bool script=op=="code.plan" || op=="code.apply" || op=="code.status";
        if(script || op=="post.plan" || op=="post.apply" || op=="post.status"){
            if((!script && !post_) || !developer_control_ || root_.filename()!="live" || SlotStorage::current(root_) || replay_)
                fail("preview.unavailable","",op,"No live developer session");
            const auto state=runtime_.status();
            if(op=="post.status" || op=="code.status")return {{"generation",runtime_.generation()},{"lock",state.at("lockSha256")}};
            const auto& id=request.at("id").get_ref<const std::string&>();
            const auto& generation=request.at("expectedGeneration");
            if(!generation.is_number_unsigned() || generation!=runtime_.generation() ||
               request.at("expectedLock")!=state.at("lockSha256"))
                fail("generation.stale","","expectedGeneration","Preview lock or generation changed");
            const auto& hex=request.at("archive").get_ref<const std::string&>();
            if(hex.empty() || hex.size()>(2u<<20) || hex.size()%2 || hex.find_first_not_of("0123456789abcdef")!=hex.npos)
                fail("request.invalid","","archive","Expected a signed package as lowercase hex (up to 1 MiB)");
            constexpr std::string_view digits="0123456789abcdef";
            std::string bytes(hex.size()/2,'\0');
            for(std::size_t n=0;n<bytes.size();++n)bytes[n]=char(digits.find(hex[n*2])*16+digits.find(hex[n*2+1]));
            const bool plan=op=="post.plan" || op=="code.plan";
            if(!plan && live_settings::present(root_/"live-settings.json"))
                fail("live.pending","","settings","Merge pending settings before changing runtime generation");
            auto copy=plan?runtime_.fork_active():nullptr;
            auto& target=plan?*copy:runtime_;
            if(fs::canonical(root_)!=root_)fail("preview.unavailable","","root","Invalid live root");
            const auto profile=read_json(root_/"profile.json");
            const auto store=root_.parent_path()/"store";
            const auto next=script ? target.preview_code(bytes,profile,id,store,plan) :
                                    target.preview_post(bytes,profile,id,store,post_,plan);
            return {{"applied",!plan},{"generation",runtime_.generation()},{"lock",plan?state.at("lockSha256"):next.at("lockSha256")},
                    {"digest",next.at("lockSha256")}};
        }
#endif
        if (op == "apply" || op=="reload.plan") {
            const auto& expected = request.at("expectedGeneration");
            if (!expected.is_number_unsigned())
                fail("request.invalid","","expectedGeneration","Unsigned generation required");
            if (expected != runtime_.generation())
                fail("generation.stale","","expectedGeneration","Active generation changed",
                     {{"generation",runtime_.generation()}});
            auto root = path_option(request,"root");
            if (!root.is_absolute() || request.at("root").get_ref<const std::string&>().find('\0') != std::string::npos)
                fail("request.invalid","","root","Absolute package directory required");
            const auto id = request.at("id").get<std::string>();
            if (id.empty() || id.size() > 128)
                fail("request.invalid","","id","Request ID required (1 to 128 bytes)");
            if(op=="reload.plan"){
                auto copy=runtime_.fork_active();
                try{
                    auto candidate=stage(root,read_json(root/"profile.json"),id,copy.get(),request.value("tracksOnly",false));
                    return {{"boundary","action"},{"hot",true},{"generation",runtime_.generation()},
                            {"digest",candidate.at("lockSha256")},{"applied",false}};
                }catch(const ModError& e){
                    const auto code=e.diagnostic.at("code").get<std::string>();
                    return {{"boundary",(code=="render.restart" || code=="save.restart")?"process":code=="chapter.restart"?"chapter":"rejected"},
                            {"hot",false},{"generation",runtime_.generation()},{"diagnostic",e.diagnostic},{"applied",false}};
                }
            }
            if(live_settings::present(root_/"live-settings.json"))
                fail("live.pending","","settings","Merge pending settings before changing runtime generation");
            auto state = stage(root,read_json(root / "profile.json"),id,nullptr,request.value("tracksOnly",false));
            root_.swap(root);
            // A developer-managed directory must not consume leftover S2
            // request.json/steps and silently switch to an unrequested lock.
            developer_control_ = true;
            record({{"event","accepted"},{"id",id},{"lock",state.at("lockSha256")}});
            return status();
        }
        if (op == "beginReplay") {
            auto id = request.at("runId").get<std::string>();
            if (id.empty() || id.size() > 128)
                fail("request.invalid","","runId","Run ID required (1 to 128 bytes)");
            replay_ = runtime_.fork_active();
            run_id_ = std::move(id);
            action_ = hit_ = 0;
            record({{"event","beginReplay"}});
            return status();
        }
        if (op == "endReplay") {
            record({{"event","endReplay"}});
            replay_.reset();
            run_id_.clear();
            action_ = hit_ = 0;
            return status();
        }
        fail("request.invalid","","op","Unknown developer command");
    }
    Json handle(const char* payload) {
        try {
            if (std::string_view(payload) == R"({"op":"progress"})") return progress();
            return dispatch(parse_json(payload,"request"));
        } catch (const ModError& e) {
            return {{"error",e.diagnostic}};
        } catch (const std::exception& e) {
            return {{"error",{{"code","request.invalid"},{"message",e.what()}}}};
        }
    }
public:
    void bind_post(const void* binding) {
        if(!binding || pinned_)throw std::runtime_error("Invalid post binding");
        std::memcpy(&post_,binding,sizeof(post_));
    }
    void mounts(char* out, std::size_t capacity) {
        if (!out || capacity!=sizeof(Pal4MountV1)) throw std::runtime_error("Invalid mount ABI");
        using Pin=std::shared_ptr<const Streams>;
        auto streams=runtime_.mounts();
        if (!streams) throw std::runtime_error("Missing mount generation");
        Pal4MountV1 v{
            new Pin(std::move(streams)),
            [](void* p,const char* key,std::uint64_t* n) noexcept {
                try {
                    auto& s=**static_cast<Pin*>(p);
                    if (!s.contains(key)) return 0;
                    *n=s.size(key);return 1;
                } catch (...) { return -1; }
            },
            [](void* p,const char* key,std::uint64_t pos,char* data,std::size_t n) noexcept {
                try { return (*static_cast<Pin*>(p))->read(key,pos,{data,n})==n ? 0 : -1; }
                catch (...) { return -1; }
            },
            [](void* p) noexcept { delete static_cast<Pin*>(p); }
        };
        std::memcpy(out,&v,sizeof(v));
    }
    void reload_wardrobe() {
        const auto base=root_/"wardrobe";
        const auto marker=base/"active.json";
        if(!fs::exists(marker)) {wardrobe_.reset();wardrobe_revision_.clear();wardrobe_actors_=Json::array();return;}
        const auto active=read_json(marker);
        if(active.value("schema",0)!=1 || !active.contains("revision"))
            throw std::runtime_error("Invalid wardrobe active record");
        if(active.at("revision").is_null()){wardrobe_.reset();wardrobe_revision_.clear();wardrobe_actors_=Json::array();return;}
        const auto rev=active.at("revision").get<std::string>();
        if(rev.size()!=32 || rev.find_first_not_of("0123456789abcdef")!=std::string::npos)
            throw std::runtime_error("Invalid wardrobe revision");
        if(rev==wardrobe_revision_ && wardrobeGeneration_==runtime_.generation())return;
        const auto root=base/"revisions"/rev;
        if(fs::is_symlink(fs::symlink_status(root)) || !fs::is_directory(root))
            throw std::runtime_error("Invalid wardrobe revision directory");
        const auto spec=read_json(root/"grant.json");
        if(spec.at("schema")!=1 || !spec.at("grants").is_array() || spec.at("grants").size()>256)
            throw std::runtime_error("Invalid wardrobe authorization");
        std::vector<wardrobe::Grant> grants;
        for(const auto& row:spec.at("grants")) {
            wardrobe::Grant grant{row.at("owner").get<std::string>(),row.at("digest").get<std::string>(),
                                  row.at("signer").get<std::string>(),{}};
            for(const auto& key:row.at("keys"))grant.keys.insert(key.get<std::string>());
            grants.push_back(std::move(grant));
        }
        auto library=std::make_shared<const Library>(discover(root/"library",read_json(root/"trust.json")));
        auto next=std::make_unique<wardrobe::Session>(library,grants,spec.at("selections"),wardrobeComponents());
        Json actors=Json::array();
        for(auto& item:spec.at("selections")){
            const auto name=item.at("actor").get<std::string>();
            if(!item.at("resource").get<std::string>().starts_with("actors/palactor/"+name+"/"))
                throw std::runtime_error("Wardrobe selected actor mismatch");
            if(std::find(actors.begin(),actors.end(),name)==actors.end())actors.push_back(name);
        }
        wardrobe_actors_=std::move(actors);
        wardrobe_=std::move(next);wardrobe_revision_=rev;wardrobeGeneration_=runtime_.generation();
        record({{"event","wardrobe.loaded"},{"revision",rev}});
    }
    // Raw responses are separate from the UTF-8 developer channel. The engine
    // never accepts an archive path from a package or exposes guest pointers.
    int actor(const char* member, char* out, std::size_t capacity) {
        if (member) {
            actor_reply_.clear();
            const auto key=std::string("actors/palactor/")+member;
            if(wardrobe_reading_ && wardrobe_)if(auto selected=componentOwner_.empty()?
                wardrobe_->actor(member):std::optional<std::vector<std::uint8_t>>(wardrobe_->extra(componentOwner_,member))) {
                if(selected->size()<9 || selected->size()>(32u<<20) ||
                   std::string_view(reinterpret_cast<const char*>(selected->data()),4)!="P4Z1")
                    throw std::runtime_error("Invalid wardrobe actor payload");
                actor_reply_.assign(reinterpret_cast<const char*>(selected->data()),selected->size());
                record({{"event","wardrobe.asset"},{"revision",wardrobe_revision_},{"key",key},{"component",componentOwner_}});
                std::snprintf(out,capacity,"%zu",actor_reply_.size());return 2;
            }
            auto content=runtime_.signed_text(key);
            if (content.is_null()) return 3;
            auto& bytes=content.at("text").get_ref<std::string&>();
            if(bytes.size()<9 || bytes.size()>(32u<<20) || !bytes.starts_with("P4Z1"))
                throw std::runtime_error("Invalid signed actor payload: "+key);
            const auto& source=content.at("handle").at("source");
            reset_observations();
            resources_.insert(source.get<std::string>());
            record({{"event","actor.asset"},{"key",key},{"source",source},
                    {"digest",content.at("digest")},{"lock",content.at("lock")},{"bytes",bytes.size()}});
            actor_reply_.swap(bytes);
            std::snprintf(out,capacity,"%zu",actor_reply_.size());
            return 2;
        }
        if(actor_reply_.empty() || capacity!=actor_reply_.size())
            throw std::runtime_error("No matching actor response");
        std::memcpy(out,actor_reply_.data(),capacity);
        std::string{}.swap(actor_reply_);
        return 0;
    }
    explicit Session(const Json& options)
        : root_(path_option(options,"root")),runtime_(make_guest,true,options.value("chapter",false)) {
        if(options.contains("store")){
            store_=path_option(options,"store");
            if(!store_.is_absolute())throw std::runtime_error("Expected absolute MOD store");
            store_root_=root_;
        }
        if (options.contains("log")) {
            log_.open(path_option(options,"log"),std::ios::app);
            if (!log_) throw std::runtime_error("Cannot open PAL4_MOD_LOG");
        }
        if (options.contains("steps")) {
            steps_ = read_json(path_option(options,"steps"));
            if (!steps_.is_array()) throw std::runtime_error("PAL4_MOD_STEPS expects an array");
            for (const auto& step : steps_)
                if (!step.is_array()) throw std::runtime_error("Expected per-hit request lists");
        }
#ifdef __ANDROID__
        // Boot only the exact lock committed by the private launcher. The
        // installed chapter must not poll desktop request files mid-action.
        developer_control_ = options.value("chapter",false);
#endif
        if(fs::exists(root_/"wardrobe"/"candidates.json"))
            wardrobeSelection_=std::make_unique<wardrobe::SelectionTransaction>(root_);
        auto state = stage(root_,read_json(root_ / "profile.json"),"boot");
        // Boot-time restore is read-only and happens before any gameplay or
        // render callbacks. A damaged/stale proposal never prevents stock play.
        if(options.value("chapter",false) && live_settings::present(root_/"live-settings.json")){
            try {
#ifdef __ANDROID__
                if(root_.filename()!="live")throw std::runtime_error("read-only trial");
#endif
                const auto values=live_settings::snapshot_all(root_,*runtime_.library(),state.at("lock"),read_json(root_/"profile.json"));
                for(const auto& [owner,_]:values.items())if(!runtime_.supports_live_settings(owner))
                    throw std::runtime_error("live settings adapter unavailable: "+owner);
                for(const auto& [owner,row]:values.items()){
                    runtime_.update_live_settings(owner,row.at("values"));liveRevisions_[owner]=row.at("revision");
                }
                record({{"event","live.restore"},{"owners",values.size()}});
            } catch(const std::exception& e){record({{"event","live.restore.rejected"},{"message",e.what()}});}
        }
        record({{"event","open"},{"lock",state.at("lockSha256")},{"hooks",state.at("lock").at("hooks")}});
    }
    // ABI v1: 0 = complete UTF-8 response, 2 = required byte count including
    // NUL. Fetch the cached response with dev.read, never repeat a mutation.
    int dev(const char* payload, char* out, std::size_t capacity) {
        if (payload) {
            auto response = handle(payload);
            if (response.contains("error")) record({{"event","rejected"},{"error",response.at("error")}});
            reply_ = response.dump(-1,' ',false,Json::error_handler_t::replace);
        } else if (reply_.empty()) {
            throw std::runtime_error("No pending developer response");
        }
        if (capacity <= reply_.size()) {
            std::snprintf(out,capacity,"%zu",reply_.size()+1);
            return 2;
        }
        std::memcpy(out, reply_.c_str(), reply_.size()+1);
        reply_.clear();
        return 0;
    }
    bool frame(const char* key,const void* descriptor) {
        if(!key || !descriptor)throw std::runtime_error("Missing engine frame");
        Pal4FrameV2 api{};
        std::memcpy(&api,descriptor,sizeof(api));
        if(!api.request)throw std::runtime_error("Missing frame transport");
        return execution().engine_frame(key,[&](const Json& command){
            const auto wire=command.dump();
            std::size_t length{};
            const auto* reply=api.request(api.context,wire.data(),wire.size(),&length);
            if(!reply || length>65536)throw std::runtime_error("Engine rejected frame request");
            return parse_json({reply,length},"frame");
        });
    }
    bool engine(const char* key,float* slot) {
        // ABI v1 carries the four bytes unchanged, not a numeric float cast.
        static_assert(sizeof(int32_t)==sizeof(float));
        if (!slot || !key) throw std::runtime_error("Missing engine argument");
        int32_t value;
        std::memcpy(&value,slot,sizeof(value));
        refresh_replay();
        bool handled=false;
        value=execution().engine_int(key,value,nullptr,&handled);
        std::memcpy(slot,&value,sizeof(value));
        return handled;
    }
    void begin() {
        refresh_replay();
        reset_observations();
        attempts_.clear();
        execution().begin_action();
        pinned_ = true;
        ++action_;
    }
    void evaluate(const Json& input, float& main_value, float& secondary) {
        refresh_replay();
        auto result = execution().physical(input);
        const auto& pair = result.at("damage");
        main_value = pair.at("main").get<float>();
        secondary = pair.at("secondary").get<float>();
        if (!pinned_) return; // Standalone probability probes are not game actions.
        if(!replay_){
            attempts_.insert(result.at("provider").get<std::string>());
            for(const auto& row:result.at("trace"))
                for(const char* role:{"handler","provider"})
                    if(row.contains(role))attempts_.insert(row.at(role).get<std::string>());
        }
        if (log_.is_open()) {
            result["input"] = input;
            result["event"] = "hit";
            if (!run_id_.empty())
                result["hitUs"] = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
            record(std::move(result));
        }
        // Test-only request injection at a reproducible mid-action boundary:
        // after calculation but before HP, reflection and secondary settlement.
        ++hit_;
        if (replay_ || developer_control_) return;
        if (step_ < steps_.size()) {
            for (const auto& request : steps_.at(step_)) update(request);
        } else poll();
        ++step_;
    }
    void end(bool success) {
        execution().end_action(success);
        if(success && !replay_ && observed_==runtime_.generation())
            committed_.insert(attempts_.begin(),attempts_.end());
        attempts_.clear();
        pinned_ = false;
        if (!success) last_request_.clear();
        record({{"event",success ? "commit" : "abort"}});
    }
};
} // namespace
} // namespace pal4::mods

#ifdef _WIN32
#define PAL4_EXPORT __declspec(dllexport)
#else
#define PAL4_EXPORT __attribute__((visibility("default")))
#endif
extern "C" PAL4_EXPORT int pal4_combat_v1(void** session, const char* operation, const char* payload,
                                         float* main_value, float* secondary, char* diagnostic,
                                         std::size_t capacity) noexcept {
    using namespace pal4::mods;
    try {
        const std::string_view op(operation);
        auto* self = static_cast<Session*>(*session);
        if (op == "open" && !self) *session = new Session(parse_json(payload,"options"));
        else if (op == "close") { delete self; *session = nullptr; }
        else if (!self) throw std::runtime_error("No combat MOD session");
        else if (op == "mounts.v1") self->mounts(diagnostic,capacity);
        else if (op == "post.bind.v1") self->bind_post(main_value);
        else if (op == "actor" || op == "actor.read")
            return self->actor(op=="actor" ? payload : nullptr,diagnostic,capacity);
        else if (op == "dev" || op == "dev.read")
            return self->dev(op == "dev" ? payload : nullptr,diagnostic,capacity);
        else if (op == "begin") self->begin();
        else if (op == "engine.i32") self->engine(payload,main_value);
        else if (op == "native.i32") return self->engine(payload,main_value)?0:3;
        else if (op == "native.frame") return self->frame(payload,main_value)?0:3;
        else if (op == "evaluate") self->evaluate(parse_json(payload,"physical"),*main_value,*secondary);
        else if (op == "commit" || op == "abort") self->end(op == "commit");
        else throw std::runtime_error("Invalid combat MOD command");
        return 0;
    } catch (const ModError& e) {
        const auto& d = e.diagnostic;
        std::snprintf(diagnostic,capacity,"%s: %s %s: %s",
                      d.at("code").get_ref<const std::string&>().c_str(),
                      d.at("package").get_ref<const std::string&>().c_str(),
                      d.at("field").get_ref<const std::string&>().c_str(),e.what());
    } catch (const std::exception& e) {
        std::snprintf(diagnostic,capacity,"%s",e.what());
    } catch (...) {
        std::snprintf(diagnostic,capacity,"Unknown combat MOD failure");
    }
    return 1;
}
