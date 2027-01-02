#include "mods.h"
#include "post_reload.h"
#include "code_revision.h"
#include "core/mods/capabilities.h"
#include "engine_hooks.h"
#include "streams.h"
#include "mount_contract.h"
#include "core/saves/layer_policy.h"
#include "core/mods/runtime_schema.h"
#include <algorithm>
#include <set>
#include <bit>
#include <exception>
#include <chrono>
#include <deque>
#include <optional>
#include <vector>
#include <cmath>

namespace pal4::mods {

struct Runtime::Generation {
    std::shared_ptr<const Streams> mounts;
    std::shared_ptr<const Library> files;
    Json lock, loaded = Json::object(), trace = Json::array(), liveSettings=Json::object();
    std::string digest;
    std::uint64_t serial;
    std::map<std::string, std::unique_ptr<Guest>> guests;
    std::map<std::string, std::pair<std::string, std::string>> sources;
    std::map<std::string, std::set<std::string>> keys;
    Json failed_sites=Json::object();
    Json site_hits=Json::object();
    Json native_sites=Json::object();
    std::map<std::pair<std::string,std::string>, std::set<std::string>> services;
    std::map<std::string,std::pair<std::string,std::string>> state_contracts;
    bool ready = false;
    bool recording = false;
    unsigned depth = 0;

    ~Generation() {
        if (lock.contains("order")) {
            const auto& order = lock.at("order");
            for (auto it=order.rbegin(); it!=order.rend(); ++it)
                guests.erase(it->get_ref<const std::string&>());
        }
    }

    Guest& guest(const std::string& id) {
        const auto it = guests.find(id);
        if (it == guests.end()) fail("module.missing", id, "entry", "No active script instance");
        return *it->second;
    }

    int32_t invoke(const std::string& id, const std::string& name, int32_t value) {
        if (depth >= 24 || trace.size() >= 4096)
            fail("call.budget", id, name, "Excessive nested callbacks");
        struct Scope {
            unsigned& depth;
            explicit Scope(unsigned& n) : depth(n) { ++depth; }
            ~Scope() { --depth; }
        } scope(depth);
        return guest(id).call(name, value);
    }

    int32_t after(const std::string& owner, const std::string& key, int32_t value) {
        if (!keys.at(owner).contains(key))
            fail("hook.unknown", owner, "functions", "Call site not owned by this module", {{"target",key}});
        if (!ready || !lock.at("hooks").contains(key)) return value;
        const auto& phases = lock.at("hooks").at(key);
        if (phases.size() != 1 || !phases.contains("after"))
            fail("hook.rebuild",owner,key,"Legacy after-only call site; rebuild the target package");
        for (const auto& h : lock.at("hooks").at(key).at("after")) {
            const auto& name = h.get_ref<const std::string&>();
            const auto slash = name.find('/');
            const auto input = value;
            value = invoke(name.substr(0,slash), name.substr(slash+1), input);
            trace.push_back({{"target",key},{"handler",name},{"input",input},{"result",value}});
        }
        return value;
    }

    int32_t intercept(const std::string& owner, const std::string& key, int32_t value, const Next& body) {
        if (!keys.at(owner).contains(key))
            fail("hook.unknown",owner,key,"Call site not owned by this module");
        if (!ready || (!recording && !lock.at("hooks").contains(key))) return body(value);
        const bool fp = key.ends_with("(f32)->f32");
        const auto as_number = [&](int32_t bits) -> Json {
            if (!fp) return bits;
            auto v = std::bit_cast<float>(bits);
            if (!std::isfinite(v)) fail("hook.numeric",owner,key,"Non-finite f32");
            return v;
        };
        const auto& all = lock.at("hooks");
        static const Json empty = Json::array();
        auto chain = [&](const char* phase) -> const Json& {
            if (!all.contains(key) || !all.at(key).contains(phase)) return empty;
            return all.at(key).at(phase);
        };
        auto run = [&](const std::string& phase, const std::string& name, int32_t input, const Next& next) {
            if (depth >= 24 || trace.size() >= 4096)
                fail("call.budget",owner,key,"Call chain exceeded the synchronous budget");
            struct Guard { unsigned& n; ~Guard(){--n;} } guard{depth};
            ++depth;
            const size_t index = trace.size();
            trace.push_back({{"target",key},{"handler",name},{"phase",phase},{"input",as_number(input)}});
            const auto pos = name.find('/');
            int32_t result = phase == "original" ? body(input)
                : guest(name.substr(0,pos)).transform(name.substr(pos+1),input,fp,next);
            trace.at(index)["result"] = as_number(result);
            return result;
        };
        for (const auto& name : chain("before"))
            value = run("before",name.get<std::string>(),value,{});
        const auto& wrappers = chain("around");
        std::function<int32_t(size_t,int32_t)> descend = [&](size_t i, int32_t x) {
            if (i == wrappers.size()) {
                const auto& replace = chain("replace");
                if (!replace.empty()) return run("replace",replace.front().get<std::string>(),x,{});
                return recording ? run("original",owner,x,{}) : body(x);
            }
            const auto name = wrappers[i].get<std::string>();
            bool used = false;
            const auto position = trace.size();
            const int32_t result = run("around",name,x,[&](int32_t arg) {
                if (std::exchange(used,true)) fail("hook.next",name,key,"next may only be called once");
                return descend(i+1,arg);
            });
            trace.at(position)["shortCircuit"] = !used;
            return result;
        };
        value = descend(0,value);
        for (const auto& name : chain("after"))
            value = run("after",name.get<std::string>(),value,{});
        return value;
    }

#include "core/mods/runtime_objects.inc"
#include "core/mods/runtime_scope.inc"
#include "core/mods/runtime_json.inc"
#include "core/mods/runtime_services.inc"

    void stage(const Factory& make) {
        for (const auto& site:engine_sites) keys["@engine"].insert(site.key);
        for(const auto& [key,chain]:lock.at("hooks").items())
            if(key.starts_with("@engine/native::")) {
                keys["@engine"].insert(key);
                native_sites[key]=native_site(key);
            }
        for (const auto& [name, source] : lock.at("resources").items()) {
            const auto id = source.get<std::string>();
            const auto path = files->at(id).manifest.at("resources").at(name).get<std::string>();
            sources.emplace(name, std::pair{id, path});
        }
        for (const auto& edge : lock.at("edges"))
            if (edge.at("kind") == "interfaces")
                services[{edge.at("from").get<std::string>(), edge.at("key").get<std::string>()}]
                    .insert(edge.at("to").get<std::string>());
        for (const auto& item : lock.at("order")) {
            const auto id = item.get<std::string>();
            const auto& p = files->at(id);
            if (!p.manifest.contains("entry") && !p.manifest.contains("wasm")) {
                loaded[id] = {{"modules",Json::array()}};
                continue;
            }
            auto& targets = keys[id];
            if (p.manifest.contains("functions"))
                for (const auto& f : p.manifest.at("functions")) targets.insert(f.at("key").get<std::string>());
            auto& instance = guests[id] = make(p);
            if (!instance) fail("module.missing", id, "entry", "No language adapter");
            instance->intercept = [this,id](const std::string& key, int32_t value, const Next& original) {
                return intercept(id,key,value,original);
            };
            instance->service = [this,id](const auto& api, const auto& name, int32_t value, const auto& provider) {
                return service(id,api,name,value,provider);
            };
            instance->services = [this,id](const Json& req){return services_dispatch(id,req);};
            instance->objects = [this,id](const Json& req){return objects_dispatch(id,req);};
            loaded[id] = instance->start(lock.at("settings").value(id,Json::object()),
                [this,id](const auto& k, int32_t v) { return after(id,k,v); });
            if(p.manifest.contains("events"))
                for(const auto& [event,handler]:p.manifest.at("events").items()){
                    instance->structured(handler.get<std::string>(),nullptr);
                    listeners[event].emplace_back(id,handler.get<std::string>());
                }
            if (p.manifest.contains("provides"))
                for (const auto& [api, offer] : p.manifest.at("provides").items())
                    if (offer.contains("methods"))
                        for (const auto& method : offer.at("methods")) {
                            if (api=="ui.actions" || api=="party.actions" || api=="battle.framework")
                                instance->check_i32_handler(method.get<std::string>());
                            else instance->check_handler(method.get<std::string>());
                        }
        }
        for (const auto& [target, phases] : lock.at("hooks").items()) {
            for (const auto& [phase, handlers] : phases.items()) {
                for (const auto& h : handlers) {
                    const auto& name = h.get_ref<const std::string&>();
                    const auto slash = name.find('/');
                    auto& module=guest(name.substr(0,slash));
                    if (target.starts_with("@service/") && target.ends_with("(json)->json"))
                        module.structured(name.substr(slash+1),nullptr);
                    else if (target.starts_with("@engine/") || target.starts_with("@service/")) module.check_i32_handler(name.substr(slash+1));
                    else module.check_handler(name.substr(slash+1));
                }
            }
        }
        check_batch_handlers();
        ready = true;
    }
};

Runtime::Runtime(Factory factory, bool require_physical, bool require_chapter)
    : factory_(std::move(factory)), require_physical_(require_physical),require_chapter_(require_chapter) {}
Runtime::~Runtime() = default;

Json Runtime::activate(std::shared_ptr<const Library> files, const Json& profile,
                       const std::string& request, const Json& locked, const std::filesystem::path& store) {
    return activate_checked(std::move(files),profile,request,locked,store,{},false);
}

// Same checked commit as desktop. A debug mailbox cannot name paths, signers,
// identities, new providers, or a profile; only code of one live guest changes.
Json Runtime::preview_code(std::string_view bytes,const Json& profile,const std::string& request,
                           const std::filesystem::path& store,bool plan) {
    if(!active_ || !require_chapter_ || in_action_ || bytes.size()>(1u<<20))
        fail("preview.unavailable","","code","Wait for a live chapter safe point");
    Json trust=Json::object();
    for(const auto& [id,guest]:active_->guests){
        const auto& pkg=active_->files->at(id);
        if(guest && pkg.manifest.at("role")=="extension" && !pkg.verified_signer.empty())
            trust[id]=pkg.verified_signer;
    }
    auto replacement=read_package_bytes(bytes,trust);
    const auto& m=replacement.manifest;
    const auto id=m.at("id").get<std::string>();
    CheckCodeRevision(active_->files->at(id),replacement);
    auto expected=active_->lock;
    expected.at("packages").at(id).at("digest")=m.at("digest");
    auto files=std::make_shared<Library>(*active_->files);
    files->at(id)=std::move(replacement);
    return activate_checked(std::move(files),profile,request,expected,store,{},plan);
}

// One signed, resource-only package in the debug preview. Trust, owners and
// all other bytes come from the running generation, never from the request.
Json Runtime::preview_post(std::string_view bytes,const Json& profile,const std::string& request,
                           const std::filesystem::path& store,const PostBindingV1& post,bool plan) {
    if(!active_ || !post || !require_chapter_ || in_action_ || bytes.size()>(1u<<20))
        fail("render.restart","","post","No active renderer at a chapter safe point");
    Json trust=Json::object();
    for(const auto& [key,value]:active_->lock.at("resources").items())if(key.starts_with("render/pass/")){
        const auto id=value.get<std::string>();
        trust[id]=active_->files->at(id).verified_signer;
    }
    auto replacement=read_package_bytes(bytes,trust);
    const auto& m=replacement.manifest;
    const auto id=m.at("id").get<std::string>();
    const auto& old=active_->files->at(id);
    if(m.at("role")!="extension" || m.contains("entry") || m.contains("wasm") ||
       replacement.files.at("mod.json")!=old.files.at("mod.json") || replacement.files.size()!=old.files.size())
        fail("render.restart",id,"mod.json","Expected unchanged post-only extension manifest");
    bool changed=false;
    std::set<std::string> allowed;
    for(const auto& [key,value]:m.at("resources").items()){
        if(!key.starts_with("render/pass/"))
            fail("render.restart",id,key,"Debug preview requires a post-only extension");
        const auto& path=value.get_ref<const std::string&>();
        allowed.insert(path);
        if(old.files.at(path)!=replacement.files.at(path)){
            if(active_->lock.at("resources").at(key)!=id)
                fail("render.restart",id,key,"Cannot edit another package's selected pass");
            changed=true;
        }
    }
    for(const auto& [path,data]:replacement.files)
        if(!old.files.contains(path) || (!allowed.contains(path) && data!=old.files.at(path)))
            fail("render.restart",id,path,"Only selected post resource bytes may change");
    if(!changed)fail("render.post.unchanged",id,"resources","No selected post change");
    // Resolve the live profile again and require exact equality except the
    // replaced package digest. Do not rewrite the launcher's lock or library.
    auto expected=active_->lock;
    expected.at("packages").at(id).at("digest")=m.at("digest");
    auto files=std::make_shared<Library>(*active_->files);
    files->at(id)=std::move(replacement);
    return activate_checked(std::move(files),profile,request,expected,store,post,plan);
}

Json Runtime::activate_checked(std::shared_ptr<const Library> files,const Json& profile,
                               const std::string& request,const Json& locked,const std::filesystem::path& store,
                               const PostBindingV1& post,bool plan) {
    bool postChanged=false;
    if (request.empty() || request.size() > 128) fail("request.invalid", "", "request", "Request ID required");
    const Json& hint = locked.is_null() && active_ ? active_->lock : locked;
    auto lock = resolve(catalog(*files), profile, hint);
    if (!locked.is_null() && lock != locked)
        fail("lock.mismatch", "", "lock", "Installed packages or choices do not reproduce the requested lock");
    const std::string digest = sha256(lock.dump());
    const auto prior = requests_.find(request);
    if (prior != requests_.end()) {
        if (pending_ && request == pending_request_ && pending_->digest == digest) return status();
        if (!active_ || prior->second != std::pair{serial_, digest})
            fail("request.conflict", "", "request", "Request ID is stale or reused with different content");
        return status();
    }
    if (pending_) fail("request.pending","","request","One candidate already scheduled for this action");
    if (require_physical_) {
        const auto providers=lock.at("providers").value("combat.physical",Json::array());
        if(providers.size()!=1)
            fail("physical.missing","","combat.physical","Select exactly one combat.physical@1 provider");
        const auto base=providers.at(0).get<std::string>();
        const auto& m = files->at(base).manifest;
        const auto offer = m.value("provides",Json::object()).value("combat.physical",Json::object());
        const auto methods = offer.value("methods",Json::array());
        if (!m.contains("entry") || std::find(methods.begin(),methods.end(),"physical") == methods.end() ||
            !matches(offer.value("version","0.0.0"), "^1.0.0"))
            fail("physical.missing",base,"combat.physical","Provider must implement combat.physical@1");
    }
    if(require_chapter_){
        const auto& resources=lock.at("resources");
        for(const auto* key:{"combat/formation","story/rules","economy/rules",
                             "presentation/services","shader/forward"}){
            if(!resources.contains(key))
                fail("chapter.missing","",key,"A signed chapter policy is required to play this world");
            const auto owner=resources.at(key).get<std::string>();
            if(files->at(owner).verified_signer.empty())
                fail("trust.missing",owner,key,"Chapter policies must be signed");
        }
        CheckLayerPolicies(resources,*files);
        if(active_){
            if(lock.value("saveBranch",std::string{})!=active_->lock.value("saveBranch",std::string{}) ||
               lock.value("saveRouter",std::string{})!=active_->lock.value("saveRouter",std::string{}))
                fail("save.restart","","saveBranch","Restart before entering a different progress branch");
            const auto renderKey=[](const std::string& key){
                return key.starts_with("shader/") || key.starts_with("render/pass/") || key=="render/selection";
            };
            const auto& priorResources=active_->lock.at("resources");
            for(const auto& [name,owner]:resources.items())if(name.starts_with("render/quality/")){
                const auto id=owner.get<std::string>();
                const auto& before=active_->lock;
                if(!before.at("packages").contains(id) || before.at("packages").at(id)!=lock.at("packages").at(id) ||
                   before.at("settings").value(id,Json::object())!=lock.at("settings").value(id,Json::object()))
                    fail("render.restart",id,name,"Quality, atlas or device settings changed; restart required");
            }
            for(const auto& [name,owner]:resources.items())if(renderKey(name)){
                if(!priorResources.contains(name) || priorResources.at(name)!=owner)
                    fail("render.restart",owner.get<std::string>(),name,"Render resource selection changed; restart required");
                const auto& next=files->at(owner.get<std::string>());
                const auto& previous=active_->files->at(owner.get<std::string>());
                const auto path=next.manifest.at("resources").at(name).get<std::string>();
                const auto oldPath=previous.manifest.at("resources").at(name).get<std::string>();
                const bool pass=name.starts_with("render/pass/");
                if(next.verified_signer!=previous.verified_signer || (pass && oldPath!=path))
                    fail("render.restart",owner.get<std::string>(),name,"Render author or post resource path changed; restart required");
                if(next.files.at(path)!=previous.files.at(oldPath)){
                    if(!pass || !post || in_action_)
                        fail("render.restart",owner.get<std::string>(),name,"Render resource changed outside an available post safe point");
                    postChanged=true;
                }
            }
            for(const auto& [name,owner]:priorResources.items())if(renderKey(name) && !resources.contains(name))
                fail("render.restart",owner.get<std::string>(),name,"Render resource removed; restart required");
            // View leases are relinquished before binding another generation.
            // Hardware sample policy and chapter-owned state still need a restart.
            auto reloadable=[](std::string_view key) {
                // Only these signed caption tables are copied on generation
                // change. Other VFS members still have chapter-long leases.
                if(key=="vfs/locales/zh-cn/ui.json" || key=="vfs/locales/zh-tw/ui.json" ||
                   key=="vfs/locales/en-us/ui.json" || key=="vfs/locales/ja-jp/ui.json" ||
                   key=="vfs/locales/it-it/ui.json")return true;
                return key=="actor/outfit" || key=="economy/offer" ||
                       key=="control/scene" || key=="view/observer" || key=="view/modal" || key=="travel/presentation" ||
                       key.starts_with("camera/layer/") || key.starts_with("outfit/layer/") ||
                       key.starts_with("pose/layer/") || key.starts_with("outfit/slot/");
            };
            auto fixed=[&](Json map){
                for(auto it=map.begin();it!=map.end();)
                    if(reloadable(it.key()))it=map.erase(it);else ++it;
                return map;
            };
            if(fixed(resources)!=fixed(active_->lock.at("resources")))
                fail("chapter.restart","","resources","Resource ownership changed; reopen the chapter");
            for(const auto& [name,ref]:active_->sources){
                if(reloadable(name) || (postChanged && name.starts_with("render/pass/")))continue;
                const auto& [id,path]=ref;
                const auto& next=files->at(id);
                const auto& previous=active_->files->at(id);
                const auto& bytes=next.files.at(next.manifest.at("resources").at(name).get<std::string>());
                if(next.verified_signer==previous.verified_signer && bytes!=previous.files.at(path) &&
                   name.starts_with("story/nodes/")){
                    // Marked CSB instruction offsets and node ordinals remain immutable.
                    auto topology=[&](const std::string& data){
                        auto doc=parse_json(data,name);
                        for(auto& step:doc.at("steps")){
                            if(step.at("op")=="dialogue")step.erase("text");
                            if(step.at("op")=="wait")step.erase("seconds");
                        }
                        return doc;
                    };
                    if(topology(bytes)==topology(previous.files.at(path)))continue;
                }
                if(next.verified_signer!=previous.verified_signer || bytes!=previous.files.at(path))
                    fail("chapter.restart",id,name,"Changed content requires a chapter rebuild");
            }
        }
    }
    auto candidate = std::make_unique<Generation>();
    ValidateExtensions(lock,*files);
    auto mounted=std::make_shared<Streams>(store);
    mounted->mount(lock,*files);
    if(!store.empty())mounted->verify(false);
    candidate->mounts=std::move(mounted);
    candidate->files = std::move(files);
    candidate->lock = std::move(lock);
    candidate->digest = digest;
    candidate->serial = serial_ + 1;
    candidate->stage(factory_);
    if (require_physical_) {
        const auto id = candidate->lock.at("providers").at("combat.physical").at(0).get<std::string>();
        candidate->guest(id).check_handler("physical");
    }
    if (in_action_) {
        pending_request_ = request;
        requests_.emplace(request,std::pair{candidate->serial,digest});
        pending_ = std::move(candidate);
        return status();
    }
    // Compile the complete selected graph, not a changed file in isolation.
    // All inputs are verified bytes held by this exact staged generation.
    struct Ticket {
        const PostBindingV1& binding;
        void* handle{};
        ~Ticket(){ if(handle)binding.finish(handle,false); }
    } ticket{post};
    if(postChanged){
        std::vector<PostInputV1> selected;
        for(const auto& [key,ref]:candidate->sources)if(key.starts_with("render/pass/")){
            const auto& [id,path]=ref;
            const auto& package=candidate->files->at(id);
            if(package.verified_signer.empty() || candidate->lock.at("packages").at(id).at("digest")!=package.manifest.at("digest"))
                fail("render.post.stale",id,key,"Post source is not bound to the candidate lock");
            const auto& source=package.files.at(path);
            if(selected.size()>=16 || source.size()>16384)
                fail("render.post.rejected",id,key,"Post source count or size exceeds budget");
            selected.push_back({key.c_str(),id.c_str(),source.data(),source.size()});
        }
        char rejection[4096]{};
        ticket.handle=post.prepare(selected.data(),selected.size(),rejection,sizeof(rejection));
        if(!ticket.handle)fail("render.post.rejected","","render/pass",rejection);
    }
    if(active_)candidate->inherit_objects(*active_);
    requests_.emplace(request, std::pair{candidate->serial, digest});
    active_.swap(candidate); // the only visibility boundary
    ++serial_;
    if(ticket.handle && !plan){
        post.finish(ticket.handle,true);
        ticket.handle=nullptr;
    }
    return status();
}

std::unique_ptr<Runtime> Runtime::fork_active() const {
    if (!active_) fail("runtime.inactive","","fork","No active generation");
    auto copy = std::make_unique<Runtime>(factory_, require_physical_,require_chapter_);
    copy->active_ = std::make_unique<Generation>();
    auto& branch = *copy->active_;
    branch.files = active_->files;
    branch.mounts = active_->mounts;
    branch.lock = active_->lock;
    branch.digest = active_->digest;
    branch.serial = copy->serial_ = active_->serial;
    branch.stage(copy->factory_);
    if(active_->objects)branch.objects=std::make_shared<Generation::ObjectBank>(*active_->objects);
    branch.object_nonce=active_->object_nonce;
    return copy;
}

std::shared_ptr<const Library> Runtime::library() const { return active_ ? active_->files : nullptr; }
std::shared_ptr<const Streams> Runtime::mounts() const {
    return active_ ? active_->mounts : nullptr;
}
bool Runtime::supports_live_settings(const std::string& owner) const {
    if(!active_ || !active_->lock.at("packages").contains(owner) || !active_->files->contains(owner))return false;
    if(active_->guests.contains(owner))return active_->guests.at(owner)->supports_live_settings();
    const auto& manifest=active_->files->at(owner).manifest;
    return !manifest.contains("entry") && !manifest.contains("wasm");
}
void Runtime::update_live_settings(const std::string& owner,const Json& values) {
    if(!active_ || in_action_ || !supports_live_settings(owner))
        fail("live.unavailable",owner,"settings","No live settings adapter at this boundary");
    if(active_->guests.contains(owner))active_->guests.at(owner)->update_live_settings(values);
    active_->liveSettings[owner]=values;
}
Json Runtime::status() const {
    if (!active_) return {{"generation",serial_},{"active", false}};
    return {{"generation",serial_},{"active",true},{"lock",active_->lock},{"lockSha256",active_->digest},
            {"liveSettings",active_->liveSettings},{"objects",active_->object_stats()},{"loaded",active_->loaded},{"instances",active_->guests.size()},
            {"engineFailures",active_->failed_sites},{"engineHits",active_->site_hits}};
}
Json Runtime::resource(const std::string& key) const {
    if (!active_ || !active_->sources.contains(key))
        fail("resource.missing", "", "key", "Unknown resource", {{"key", key}});
    const auto& [owner,path] = active_->sources.at(key);
    return {{"generation",serial_},{"key",key},{"source",owner},{"path",path}};
}
Json Runtime::signed_text(const std::string& key) const {
    if (!active_) fail("runtime.inactive","","resource","No active generation");
    if (!active_->sources.contains(key)) return nullptr;
    const auto handle = resource(key);
    const auto& package = active_->files->at(handle.at("source").get<std::string>());
    if (package.verified_signer.empty()) fail("trust.missing","","resource","Unsigned text resource");
    return {{"handle",handle},{"author",package.verified_signer},{"lock",active_->digest},
            {"digest",package.manifest.at("digest")},{"text",read(handle)}};
}
std::string Runtime::read(const Json& handle) const {
    if (!active_ || !handle.is_object() || !handle.contains("generation") ||
        handle.at("generation") != serial_ || !handle.contains("key") || !handle.at("key").is_string())
        fail("handle.stale", "", "handle", "Inactive or expired resource handle");
    if (resource(handle.at("key").get<std::string>()) != handle)
        fail("handle.invalid", "", "handle", "Resource owner or path changed");
    return active_->files->at(handle.at("source").get<std::string>()).files.at(handle.at("path").get<std::string>());
}
Json Runtime::call(const std::string& id, const std::string& function, int32_t input) {
    if (!active_) fail("runtime.inactive",id,"call","No active generation");
    Generation::ObjectGuard guard(*active_);
    active_->trace.clear();
    auto result = active_->invoke(id,function,input);
    return {{"generation",serial_},{"result",result},{"trace",active_->trace}};
}
int32_t Runtime::engine_int(const std::string& key,int32_t input,Json* receipt,bool* handled) {
    if(handled)*handled=false;
    if (!active_) fail("runtime.inactive","","engine.call","No active generation");
    auto& g=*active_;
    const auto& table=engine_functions();
    if (!table.contains(key) && !g.native_sites.contains(key)) fail("hook.target","@engine",key,"Unregistered engine site");
    const auto& site=table.contains(key)?table.at(key):g.native_sites.at(key);
    if(site.value("channel","")=="frame")
        fail("hook.frame","@engine",key,"A live engine frame is required");
    const auto valid=[&](int32_t v) {return v>=site.at("min").get<int32_t>() && v<=site.at("max").get<int32_t>();};
    if (!valid(input)) fail("engine.range","@engine",key,"Input outside site domain");
    if (receipt) *receipt={{"generation",serial_},{"result",input},{"trace",Json::array()}};
    if (!g.lock.at("hooks").contains(key)) return input;
    if (!g.failed_sites.contains(key)) {
        g.trace.clear();
        try {
            Generation::ObjectGuard guard(g);
            const auto result=g.intercept("@engine",key,input,[](int32_t n){return n;});
            if (!valid(result)) fail("engine.range","@engine",key,"Result outside site domain");
            if (receipt) {
                (*receipt)["result"]=result;
                (*receipt)["trace"]=g.trace;
            } else {
                // Bounded, per-generation gameplay evidence. CLI probes use
                // receipts and cannot masquerade as movement/script hits.
                auto& hit=g.site_hits[key];
                if (hit.is_null()) hit={{"count",std::uint64_t{0}},{"input",input},{"result",result}};
                ++hit.at("count").get_ref<std::uint64_t&>();
            }
            if(handled)*handled=true;
            return result;
        } catch (const ModError& e) {
            g.failed_sites[key]=e.diagnostic;
        } catch (const std::exception&) {
            g.failed_sites[key]={{"code","engine.failure"},{"field",key}};
        }
    }
    // Bypass this entire failed chain until the next activation. Do not
    // re-run guest side effects or return a partially transformed value.
    if (receipt) (*receipt)["fallback"]=g.failed_sites.at(key);
    return input;
}

#include "core/mods/runtime_frame.inc"

Json Runtime::engine_request(const Json& request) {
    const auto op=request.at("op").get<std::string>();
    if(op=="capabilities.inspect")return capabilities();
    if(op=="trace.inspect"){
        if(!active_)fail("runtime.inactive","","trace","No active generation");
        return active_->inspect_activity(request);
    }
    if(op=="scope.inspect" || op=="scope.emit"){
        if(!active_)fail("runtime.inactive","","scope","No active generation");
        return op=="scope.inspect"?active_->inspect_scopes():active_->emit(request);
    }
    if (op=="engine.list") return engine_functions();
    if (op=="service.call" || op=="service.batch" || op=="service.describe" || op=="service.json") {
        if(!active_)fail("runtime.inactive","","services","No active generation");
        return active_->services_dispatch("",request);
    }
    if (op!="engine.call" && op!="ui.action")
        fail("request.invalid","","op","Unknown engine operation");
    const auto& n=request.at("value");
    if (!n.is_number_integer() || (n.is_number_unsigned() ? n.get<uint64_t>()>INT32_MAX :
        (n.get<int64_t>()<INT32_MIN || n.get<int64_t>()>INT32_MAX)))
        fail("request.invalid","","value","Expected i32");
    const auto value=n.get<int32_t>();
    Json reply;
    if (op=="engine.call") {
        engine_int(request.at("key").get<std::string>(),value,&reply);
        return reply;
    }
    const auto owner=request.at("owner").get<std::string>();
    const auto name=request.at("handler").get<std::string>();
    if (!active_) fail("runtime.inactive",owner,"ui.action","No active generation");
    Generation::ObjectGuard guard(*active_);
    ValidateAction(active_->lock,*active_->files,owner,name);
    const auto arg=engine_int(engine_sites[static_cast<unsigned>(EnginePoint::UiAction)].key,value,&reply);
    auto action=call(owner,name,arg);
    for (auto& row:action.at("trace")) reply["trace"].push_back(std::move(row));
    reply["result"]=action.at("result");
    return reply;
}

Json Runtime::physical(const Json& input) {
    if (!active_ || !require_physical_) fail("physical.missing","","physical","Provider is not active");
    auto& current = *active_;
    Generation::ObjectGuard guard(current);
    current.trace.clear();
    struct Reset { bool& value; ~Reset(){value=false;} } reset{current.recording};
    current.recording = true;
    const auto id = current.lock.at("providers").at("combat.physical").at(0).get<std::string>();
    auto pair = current.guest(id).physical(input);
    Json result={{"generation",serial_},{"lock",current.digest},{"provider",id},{"damage",pair},{"trace",current.trace}};
    if(current.listeners.contains("combat.damage"))
        result["events"]=current.emit({{"event","combat.damage"},{"scope","damage"},{"close",true},
                                      {"snapshot",{{"damage",pair}}}});
    return result;
}
void Runtime::begin_action() {
    if (in_action_ || !active_) fail("action.invalid","","begin","Nested or inactive action");
    active_->object_checkpoint=active_->objects;
    in_action_ = true;
}
void Runtime::end_action(bool success) noexcept {
    if(in_action_ && active_){
        if(!success)active_->objects.swap(active_->object_checkpoint);
        active_->object_checkpoint.reset();
    }
    in_action_ = false;
    if (!pending_) return;
    if (success) {
        pending_->inherit_objects(*active_);
        active_.swap(pending_);
        ++serial_;
    } else requests_.erase(pending_request_);
    pending_.reset();
    pending_request_.clear();
}
void Runtime::deactivate() {
    if (in_action_) fail("action.busy","","stop","Cannot unload a pinned generation");
    if (active_) { active_.reset(); ++serial_; }
}
} // namespace pal4::mods
