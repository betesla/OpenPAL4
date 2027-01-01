#include "story_nodes.h"
#include "dialogue_observation.h"
#include "story_content.h"
#include "story_recovery.h"
#include "core/combat/encounter_vitals.h"
#include "core/inventory/inventory.h"
#include "ui/game/dialog.h"
#include "story_portrait.h"
#include "live_state.h"
#include "core/mods/story_nodes.h"
#include "core/mods/content_registry.h"
#include "core/mods/story_cue.h"
#include "core/combat/handoff.h"
#include "core/session/game_session.h"
#include "core/saves/layer_namespaces.h"
#include "core/session/save.h"
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include "p0_bridge.h"
#include "dev_provider.h"

namespace pal4::mods {
using namespace portable;
struct StoryNodes::State final:story::Cue {
    // Cues resume only on reentry to the exact paused VM's BC_LINE. The
    // engine, not the package, retains locals, call stack and wait tokens.
    story::Nodes nodes;
    std::vector<TextContent> sources;
    std::vector<std::size_t> order,chain;
    std::size_t cursor{};
    std::uint64_t revision=contentRevision;
    ChapterHost* host{};
    const story::Node* node{};
    const void* vm{};
    std::uint64_t context{},token{},before{};
    std::size_t pc{};
    int startStory{};
    bool request{},combat{},room{},enemy{},abort{};
    bool cueBusy{};
    std::optional<StoryChoiceView> parked;
    std::uint64_t choiceId{};
    void releaseChoice(){
        if(!parked)return;
        auto& choice=host->story_choice;
        if(!choice.View().visible && (!choiceId || choice.View().id==choiceId))
            choice.ExchangeInactive(*parked);
        parked.reset();choiceId=0;
    }
    story::Completions completions;
    std::uint64_t invocation{},operation{},pendingContext{},pendingTag{};
    const void* pendingVm{};
    bool claimed{},legacyHp{},legacyMp{},preserve{};
    std::string outcome;
    std::set<std::string> resources;
    StoryRecovery recovery;
    story::Json baseline;
    story::Json snapshot()const{
        story::Json rows=story::Json::array(),items=story::Json::array();
        for(const auto& p:host->players.Slots())if(p.inventory_enabled)
            rows.push_back({p.role.Number("ROLE_ID"),p.progress.hp,p.progress.mp,p.progress.experience,
                            p.progress.effective.core[0],p.progress.effective.core[2]});
        for(const auto& i:host->inventory->Records())items.push_back({i.id,i.count,i.sequence});
        return {{"party",rows},{"items",items},{"money",host->inventory->Money()},
                {"story",host->game_globals[0]}};
    }
    CombatLineup formation;
    bool custom{};
    std::string checkpoint;
    bool scriptedTest{},published{};
    unsigned polls{};
    bool subscribed{};
    story::Json event(const char* type,story::Json snapshot,bool ownerOnly=false,bool close=false){
        if(!subscribed || !node)return nullptr;
        const auto& src=source();
        snapshot["node"]=node->key;snapshot["step"]=pc;snapshot["story"]=startStory;
        snapshot["owner"]=node->owner;
        story::Json req={{"op","scope.emit"},{"event",type},{"generation",src.generation},
            {"scope","cue."+std::to_string(context)+"."+std::to_string(invocation)},
            {"snapshot",std::move(snapshot)},{"close",close}};
        if(ownerOnly)req["owner"]=node->owner;
        const auto result=story::Json::parse(DevRequest(req.dump()),nullptr,false);
        if(!result.contains("results"))return nullptr;
        for(const auto& [id,reply]:result.at("results").items())
            if(reply.contains("error"))host->trace<<"MOD event rejected owner="<<id<<" detail="<<reply.at("error")<<std::endl;
        return result.at("results").value(node->owner,story::Json(nullptr));
    }

    State(){
        story::Registry dependencies;
        for(auto& [key,src]:SelectedContent("story/content/"))
            dependencies.add(src.package,story::Json::parse(src.text));
        for(auto& [key,source]:SelectedContent("story/nodes/")){
            nodes.add(source.package,key,story::Json::parse(source.text));
            auto& n=nodes.entries.back();
            story::Json requirements=story::Json::object();
            for(const auto& step:n.program){
                if(step.at("op")!="room" && step.at("op")!="battle")continue;
                const auto& table=step.at("op")=="room"?dependencies.rooms:dependencies.enemies;
                const auto id=story::Name(step.at("key"));
                requirements[story::Name(step.at("op"))+"/"+id]=table.at({n.owner,id});
            }
            if(!requirements.empty())n.fingerprint=story::FlowHash({
                {"steps",story::Json::array()},{"logic",n.fingerprint},{"dependencies",requirements}});
            source.text.clear();sources.push_back(std::move(source));
        }
        if(nodes.entries.empty())return;
        nodes.validateLinks();
        const auto scopes=story::Json::parse(DevRequest(R"({"op":"scope.inspect"})"),nullptr,false);
        subscribed=scopes.contains("listeners") && !scopes.at("listeners").empty();
        const auto status=story::Json::parse(DevRequest(R"({"op":"status"})"));
        for(const auto& [key,_]:status.at("lock").at("resources").items())resources.insert(key);
        for(const auto& owner:status.at("lock").at("order"))for(std::size_t i=0;i<nodes.entries.size();++i)
            if(owner==nodes.entries[i].owner)order.push_back(i);
        story::Require(order.size()==nodes.entries.size(),"story node ownership changed");
        std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){
            return nodes.entries[a].phase<nodes.entries[b].phase;
        });
        for(auto& src:sources)
            story::Require(status.at("generation")==src.generation,"mixed node generation");
    }
    ~State()override{
        if(story::activeCue==this){story::activeCue=nullptr;releaseWait();}
        if(node && host){
            try{event("story.exit",{{"success",false}},false,true);}catch(...){}
            // A window may have closed immediately before stack destruction.
            // Its outstanding completion still belongs to the stack, not us.
            parked.reset();cleanup();live::node={};
        }
    }
    const TextContent& source()const{return sources.at(std::size_t(node-nodes.entries.data()));}
    static constexpr std::string_view schema="story-node:1";
    story::Json records()const{
        const auto& src=source();
        LayerRegistry registry;
        registry[src.package]={src.author,1,[](std::string_view old){return old==schema;},{}};
        auto mounted=portable::records::Mount(host->save_layers,registry,portable::records::nodes);
        story::Require(!mounted.suspended.contains(src.package),"checkpoint layer suspended");
        if(auto found=mounted.active.find(src.package);found!=mounted.active.end()){
            const auto& l=found->second;
            story::Require(l.baseline==schema && l.schema==1 && l.payload.size()<65536,
                           "incompatible node save layer");
            auto doc=story::Json::parse(std::string_view(reinterpret_cast<const char*>(l.payload.data()),l.payload.size()));
            story::Require(doc.is_object() && doc.size()<=64,"invalid node checkpoint directory");
            return doc;
        }
        return story::Json::object();
    }
    // A hidden automation run may publish a disposable branch against its
    // pre-event input. Never serialize an in-flight CSB stack or a live arena.
    void publishTestAnchor(){
        if(!scriptedTest || published)return;
        const auto* directory=std::getenv("PAL4_TEST_STORY_ANCHOR");
        if(!directory || !*directory)return;
        const std::filesystem::path root(directory);
        const auto slot=root/"save/0.dat";
        story::Require(root.is_absolute() && std::filesystem::is_regular_file(slot) &&
                       !std::filesystem::exists(root/"save/21.dat") && !std::filesystem::exists(root/"save/21.png"),
                       "expected a new private checkpoint destination");
        const auto load=[](const auto& path,std::uintmax_t limit){
            const auto size=std::filesystem::file_size(path);
            story::Require(size>0 && size<=limit,"invalid checkpoint input");
            std::vector<std::uint8_t> data(size);
            std::ifstream file(path,std::ios::binary);
            story::Require(bool(file.read(reinterpret_cast<char*>(data.data()),size)),"short checkpoint read");
            return data;
        };
        const auto input=load(slot,64u<<20);
        std::vector<std::uint8_t> preview;
        if(std::filesystem::is_regular_file(root/"save/0.png"))preview=load(root/"save/0.png",1u<<20);
        const auto base=DecodeLayerArchive(std::as_bytes(std::span(input)));
        PublishChapterAnchor(*host,root,21,base.base,preview);
        published=true;
        host->trace<<"story checkpoint published=21 baseBytes="<<base.base.size()<<std::endl;
    }
    void persist(const std::string& label){
        if(preserve)return;
        auto doc=records();
        const auto& src=source();
        if(label.empty()){
            if(!doc.contains(node->key))return;
            doc.erase(node->key);
        }else{
            doc[node->key]={{"label",label},{"digest",src.digest},{"story",startStory},
                            {"flow",node->fingerprint},{"schema",node->checkpointSchema}};
            if(operation && node->labels.at(label)+1==pc){
                const auto& step=node->program.at(pc);
                doc[node->key]["wait"]={{"name",step.at("name")},{"ticket",operation},{"polls",polls}};
            }
        }
        const auto text=doc.dump();
        story::Require(text.size()<65536,"checkpoint directory full");
        const auto bytes=std::as_bytes(std::span(text));
        LayerRegistry registry;
        registry[src.package]={src.author,1,[](std::string_view old){return old==schema;},{}};
        portable::records::Commit(host->save_layers,[&](SaveLayers& candidate){
            portable::records::Put(candidate,registry,portable::records::nodes,
                {src.package,src.author,std::string(schema),1,{},{bytes.begin(),bytes.end()}});
            candidate.lock=src.lock;
        },[&](SaveLayers& next){if(!label.empty())recovery.publish(*host,next,startStory);});
        if(label.empty())recovery.retire=true;
        checkpoint=label;
        host->trace<<"story checkpoint="<<(label.empty()?"retired":label)<<" key="<<node->key<<std::endl;
        if(!label.empty())publishTestAnchor();
    }
    void restore(){
        if(std::none_of(node->program.begin(),node->program.end(),
                [](const auto& step){return step.at("op")=="checkpoint";}))return;
        const auto doc=records();
        if(!doc.contains(node->key))return;
        const auto& row=doc.at(node->key);
        const auto original=story::MatchCheckpoint(*node,row,source().digest,startStory);
        auto label=original;
        if(label.empty()){
            preserve=true;
            host->trace<<"story checkpoint suspended key="<<node->key<<" reason=chapter/schema/flow"
                       <<" expected="<<node->fingerprint<<std::endl;
            return;
        }
        // Migration validates the old chapter and flow first. Only then
        // consult this signed owner's receipt from that same save snapshot.
        for(const auto& step:node->program){
            if(!step.contains("recoverWin"))continue;
            const auto& jump=step.at("recoverWin");
            if(jump.at("from")!=label && jump.at("to")!=label)continue;
            label=story::RecoverWin(*node,label,encounterJournal());
            if(label!=original)
                host->trace<<"story victory restore="<<label<<" from="<<original<<" key="<<node->key<<std::endl;
            break;
        }
        const auto target=node->labels.at(label);
        story::Require(node->program.at(target).at("op")=="checkpoint","not a public checkpoint");
        checkpoint=label;
        pc=target+1;
        if(label==original && row.contains("wait") && row.value("flow","")==node->fingerprint){
            const auto& step=node->program.at(pc);
            const auto& wait=row.at("wait");
            story::Fields(wait,{"name","ticket","polls"});
            story::Require(step.at("op")=="await" && step.at("name")==wait.at("name") &&
                wait.at("ticket").is_number_unsigned() && wait.at("ticket")>0 &&
                wait.at("ticket")<=9007199254740991ULL && story::Integer(wait.at("polls"))>=0 &&
                story::Integer(wait.at("polls"))<story::Integer(step.at("limit")),"invalid saved wait");
            operation=wait.at("ticket").get<std::uint64_t>();polls=wait.at("polls").get<unsigned>();
            if(step.contains("cancel"))story::cancelableStoryTicket=operation;
            host->trace<<"story wait restored ticket="<<operation<<" polls="<<polls<<std::endl;
        }
        if(!row.contains("flow") || row.at("digest")!=source().digest){
            persist(label);
            host->trace<<"story checkpoint migrated key="<<node->key<<" schema="<<node->checkpointSchema<<std::endl;
        }
        host->trace<<"story restore="<<label<<" key="<<node->key<<std::endl;
    }
    void clearBattle(){
        if(custom){
            for(const auto& row:encounterVitals.members)if(row.copied)
                host->trace<<"story combat copy role="<<row.role<<" hp="<<row.hp<<" mp="<<row.mp<<std::endl;
            encounterVitals={};
        }
        if(custom)host->players.SetCombatLineup(std::move(formation));
        if(enemy)UnbindStoryEnemy(*host,node->owner);
        custom=enemy=combat=false;
    }
    void cleanup(){
        dialogue::Release(this);
        releaseWait();
        legacyHp=legacyMp=false;
        releaseChoice();
        clearBattle();
        if(room)LeaveStoryRoom(*host,node->owner);
        room=false;
    }
    void releaseWait()noexcept{
        if(operation && story::cancelableStoryTicket==operation)story::cancelableStoryTicket=0;
        if(operation && story::cancelledStoryTicket==operation)story::cancelledStoryTicket=0;
        operation=0;polls=0;
    }
    bool awaitReady(const story::Json& s){
        if(!story::storyHasFocus)return false;
        static std::uint64_t nextWait=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        if(!operation){
            operation=++nextWait;
            if(s.contains("cancel"))story::cancelableStoryTicket=operation;
            if(!checkpoint.empty() && node->labels.at(checkpoint)+1==pc)persist(checkpoint);
            host->trace<<"story wait started ticket="<<operation<<" source="<<s.value("source","event")<<std::endl;
        }
        nextWait=std::max(nextWait,operation);
        ++polls;
        const auto type=s.value("source","event"),target=s.value("target","");
        bool cancelled=story::cancelledStoryTicket==operation;
        std::optional<bool> answer;
        if(!cancelled && type=="event"){
            const auto reply=event("story.await",{{"name",s.at("name")},{"poll",polls},
                                    {"ticket",operation},{"checkpoint",checkpoint}},true);
            if(!reply.is_object() || reply.contains("error"))answer=false;
            else if(reply.value("cancelled",false))cancelled=true;
            else if(reply.contains("branch"))answer=reply.at("branch").get<bool>();
        }else if(type=="resource")answer=resources.contains(target);
        else if(type=="dialogue" && (!host->dialog || !host->dialog->Visible()))answer=true;
        else if(type=="battle" && !outcome.empty()){answer=target==outcome;outcome.clear();}
        else if(type=="map" && host->arena){
            const auto& d=host->arena->description;
            if(d.world+"/"+d.scene==target && ChapterWorldReady(*host))answer=true;
        }
        if(!cancelled && !answer && polls<unsigned(story::Integer(s.at("limit")))){
            // Bound loss of an elapsed-frame budget without writing at 60 Hz.
            if(polls%300==0 && !checkpoint.empty() && node->labels.at(checkpoint)+1==pc)persist(checkpoint);
            return false;
        }
        const auto edge=cancelled && s.contains("cancel")?"cancel":answer.value_or(false)?"yes":"no";
        pc=node->labels.at(story::Name(s.at(edge)));
        host->trace<<"story await ticket="<<operation<<" source="<<type<<" result="<<edge<<std::endl;
        releaseWait();
        return true;
    }
    bool complete(bool success,std::size_t& resume){
        try{event("story.exit",{{"success",success}},false,true);}
        catch(const std::exception& e){host->trace<<"story listener failed: "<<e.what()<<std::endl;}
        cleanup();
        live::node={};
        cueBusy=false;
        if(success && !checkpoint.empty())persist({});
        completions.finish(context,*node,invocation,success);
        if(success && !node->chain && (node->skipAnchor || node->resume))claimed=true;
        if(claimed)resume=std::size_t(token>>16);
        if(!success)pendingVm=nullptr;
        host->trace<<"story node exit="<<node->key<<" mode="<<(success?"resume":"original")<<std::endl;
        node=nullptr;request=abort=false;checkpoint.clear();
        if(success && cursor<chain.size() && revision==contentRevision)return true;
        vm=nullptr;
        return false;
    }
    bool wait(const void* execution,IScriptServices& services,const ScriptGlobals& globals,
              const Local& read,std::uint64_t tag,std::size_t& resume)override{
        if(!host || !host->game || &globals!=&host->game_globals)return false;
        if(vm && (vm!=execution || token!=tag))return false;
        try{
            if(!node){
                if(revision!=contentRevision){vm=nullptr;return false;}
                if(!vm){
                    const bool post=(tag&story::postMarker)!=0;
                    const auto key=tag&0x7fff;
                    const auto& first=nodes.entries.at(key-1);
                    const auto current=host->game->TopId();
                    if(post && !(pendingVm==execution && pendingTag==key && pendingContext==current))return false;
                    pendingVm=nullptr;
                    claimed=false;
                    cursor=0;chain.clear();
                    for(const auto i:order){
                        const auto& item=nodes.entries[i];
                        if(!story::SameAnchor(first,item))continue;
                        if(post && item.phase!=story::Node::Phase::after)continue;
                        chain.push_back(i);
                    }
                    if(chain.empty())return false;
                    vm=execution;context=host->game->TopId();token=tag;
                }
                // Test and consume only when starting the node. Collecting
                // the whole chain up front loses same-cue receipts on abort.
                while(cursor<chain.size()){
                    const auto& item=nodes.entries[chain[cursor]];
                    if(item.phase==story::Node::Phase::after && !claimed && !(tag&story::postMarker)){
                        pendingVm=execution;pendingTag=tag&0x7fff;pendingContext=context;
                        cursor=chain.size();break;
                    }
                    if(std::all_of(item.conditions.begin(),item.conditions.end(),
                                   [&](const auto& test){return test.matches(globals,read);}) &&
                       completions.consume(context,item))break;
                    ++cursor;
                }
                if(cursor==chain.size()){
                    if(claimed)resume=std::size_t(token>>16);
                    vm=nullptr;return false;
                }
                const auto& n=nodes.entries.at(chain.at(cursor++));
                node=&n;pc=0;startStory=globals[0];preserve=false;outcome.clear();++invocation;
                if(scriptedTest && host->inventory){
                    baseline=snapshot();
                    host->trace<<"story isolation before="<<baseline.dump()<<" key="<<n.key<<std::endl;
                }
                host->trace<<"story node enter="<<n.key<<" entry="<<n.entry<<" story="<<startStory<<std::endl;
                polls=0;restore();
                event("story.enter",{{"restored",!checkpoint.empty()}});

            }
            if(request || combat || cueBusy)return true;
            if(abort || revision!=contentRevision)return complete(false,resume);
            while(pc<node->program.size()){
                const auto& s=node->program.at(pc);
                const auto& op=s.at("op");
                live::node={node->key,node->owner,op.get<std::string>(),pc,room};
                if(op=="original" || op=="resume")return complete(op=="resume",resume);
                if(op=="choice"){
                    auto& choice=host->story_choice;
                    if(!parked){
                        StoryChoiceView previous;
                        choice.ExchangeInactive(previous);
                        parked.emplace(std::move(previous));
                        for(auto& item:s.at("options"))
                            services.Invoke({162,globals[0],{item.at("text").get<std::string>()}});
                        services.Invoke({206,globals[0],{std::int32_t(story::Integer(s.at("cancel")))}});
                        auto response=services.Invoke({307,globals[0],{s.at("question").get<std::string>()}});
                        story::Require(response.suspend && choice.View().visible,"native selection did not suspend");
                        choiceId=choice.View().id;
                        host->trace<<"story choice open step="<<pc<<" id="<<choiceId<<std::endl;
                        return true;
                    }
                    story::Require(choice.View().id==choiceId && !choice.View().visible,"stale choice completion");
                    auto index=choice.View().last_selection;
                    releaseChoice();
                    story::Require(index>=0 && unsigned(index)<s.at("options").size(),"invalid choice completion");
                    auto target=story::Name(s.at("options").at(index).at("to"));
                    host->trace<<"story choice answered step="<<pc<<" index="<<index<<" to="<<target<<std::endl;
                    pc=node->labels.at(target);continue;
                }
                if(op=="await"){
                    if(!awaitReady(s))return true;
                    continue;
                }
                if(op=="branch"){
                    pc=node->labels.at(story::Name(s.at(story::Predicate(s.at("if")).matches(globals,read)?"yes":"no")));
                    continue;
                }
                if(op=="label"){++pc;continue;}
                if(op=="jump"){pc=node->labels.at(story::Name(s.at("to")));continue;}
                if(op=="checkpoint"){
                    story::Require(!room && !combat,"checkpoint inside temporary state");
                    persist(story::Name(s.at("name")));++pc;continue;
                }
                if(op=="wait" || op=="dialogue"){
                    ScriptCall call{239,globals[0],{}};
                    if(op=="wait")call.arguments={s.at("seconds").get<double>()};
                    else{
                        call.system_id=240;
                        if(s.contains("portrait")){
                            const auto key=story::Name(s.at("portrait"));
                            ShowStoryPortrait(services,globals[0],key,s.at("left").get<bool>());
                            host->trace<<"story portrait="<<key<<" member="<<portraitPage.first<<std::endl;
                        }
                        call.arguments={s.at("text").get<std::string>(),s.value("voice",std::string{})};
                    }
                    host->trace<<"story node step="<<pc<<" op="<<op<<std::endl;
                    ++pc;
                    // ScriptStack owns suspension and rejects a stale external
                    // token. No game service is replayed on a later poll.
                    if(op=="dialogue")dialogue::Release(this);
                    services.Invoke(call);
                    if(op=="dialogue" && s.contains("speaker")){
                        const auto hint=dialogue::Parse(s.at("speaker"));
                        const bool bound=dialogue::Publish(*host,this,hint);
                        host->trace<<"story dialogue identity="<<(bound?"bound":"unavailable")<<std::endl;
                    }
                    return true;
                }
                if(op=="call"){
                    const auto name=story::Name(s.at("name"));
                    const auto sig=story::Describe(name,true);
                    // Only legacy *node* calls are intercepted. Never change
                    // the base CSB's authoritative party recovery service.
                    if(sig.id==114 || sig.id==115){
                        (sig.id==114?legacyHp:legacyMp)=true;
                        host->trace<<"story staged vital="<<name<<" step="<<pc<<std::endl;
                        ++pc;continue;
                    }
                    ScriptCall call{sig.id,globals[0],{}};
                    for(std::size_t i=0;i<sig.args.size();++i){
                        const auto& value=s.at("args").at(i);
                        switch(sig.args[i]){
                        case 'i':call.arguments.emplace_back(story::Integer(value));break;
                        case 's':call.arguments.emplace_back(value.get<std::string>());break;
                        case 'b':call.arguments.emplace_back(value.get<bool>());break;
                        case 'd':call.arguments.emplace_back(value.get<double>());break;
                        case 'f':call.arguments.emplace_back(value.get<float>());break;
                        default:throw std::logic_error("unsupported presentation argument");
                        }
                    }
                    host->trace<<"story node call="<<name<<" step="<<pc<<std::endl;
                    ++pc;
                    if(services.Invoke(call).suspend)return true;
                    continue;
                }
                request=true;
                return true;
            }
            throw std::runtime_error("story program did not terminate");
        }catch(const std::exception& e){
            host->trace<<"story node rejected: "<<e.what()<<std::endl;
            return node?complete(false,resume):false;
        }
    }
    void start(const story::Json& s){
        auto& h=*host;
        story::Require(h.combat_host && h.combat_scripts && h.combat_scripts->HandoffBound() &&
                       h.combat_scripts->PendingMonsters().empty(),"combat busy");
        before=h.application_states->LastCombatResult().sequence;
        const auto id=BindStoryEnemy(h,node->owner,story::Name(s.at("key")),s.value("gameOver",false));enemy=true;
        ChapterCombatHandoff handoff(*h.combat_host);
        ChapterCombatScripts commands(h.trace);
        commands.BindHandoff(handoff);
        commands.Invoke({{},ScriptCall{92,h.game_globals[0],{std::int32_t(id),std::int32_t(1)}}});
        if(s.contains("bgm"))commands.Invoke({{},ScriptCall{94,h.game_globals[0],{story::Name(s.at("bgm"))}}});
        if(s.contains("camera"))commands.Invoke({{},ScriptCall{95,h.game_globals[0],{story::Name(s.at("camera"))}}});
        if(s.contains("groundCamera"))commands.Invoke({{},ScriptCall{218,h.game_globals[0],{story::Name(s.at("groundCamera"))}}});
        if(s.value("gameOver",false))
            commands.Invoke({{},ScriptCall{93,h.game_globals[0],{true,std::int32_t(0),std::int32_t(0),std::int32_t(0)}}});
        formation=h.players.BattleLineup();
        auto lineup=story::EncounterFormation(s);
        const auto party=lineup.temporary_roles;
        const auto vitals=s.value("initialVitals",story::Json::object());
        if(s.contains("settlement") && s.at("settlement").contains("items")){
            for(auto& [key,_]:s.at("settlement").at("items").items())
                story::Require(h.inventory && h.inventory->HasDefinition(std::stoul(key)),"unknown settlement item");
        }
        lineup.enemy_hud=formation.enemy_hud;
        h.players.SetCombatLineup(std::move(lineup));custom=true;
        encounterVitals.bind(h.players.Slots(),party,vitals.value("hp",legacyHp?"full":"inherit")=="full",
                             vitals.value("mp",legacyMp?"full":"inherit")=="full");
        legacyHp=legacyMp=false;
        commands.Invoke({{},ScriptCall{96,h.game_globals[0],{story::Name(s.at("world"))}}});
        story::Require(h.application_states->CurrentStateId()==3u,"combat handoff refused");
        combat=true;
        event("battle.begin",{{"key",id},{"party",story::Participants(s)}});
        h.trace<<"story node battle="<<id<<" party="<<story::Participants(s)<<std::endl;
    }
    LayerRegistry encounterRegistry()const{
        const auto& src=source();
        return {{src.package,{src.author,1,[](std::string_view v){return v=="encounter.1";},{}}}};
    }
    story::Json encounterJournal()const{
        const auto& src=source();
        auto registry=encounterRegistry();
        const portable::records::Key key{"encounter"};
        auto mounted=portable::records::Mount(host->save_layers,registry,key);
        story::Require(!mounted.suspended.contains(src.package),"encounter journal suspended");
        auto journal=story::Json::object();
        if(auto it=mounted.active.find(src.package);it!=mounted.active.end()){
            const auto& raw=it->second.payload;
            journal=story::Json::parse(std::string_view(reinterpret_cast<const char*>(raw.data()),raw.size()));
        }
        return journal;
    }
    story::Json settle(const story::Json& s){
        if(outcome!="win" || !s.contains("settlement"))return nullptr;
        const auto& src=source();
        auto registry=encounterRegistry();
        const portable::records::Key key{"encounter"};
        auto journal=encounterJournal();
        const auto fresh=story::Settle(journal,s,node->key,outcome);
        if(fresh){
            const auto data=journal.dump();
            const auto bytes=std::as_bytes(std::span(data));
            portable::records::Commit(host->save_layers,[&](SaveLayers& candidate){
                portable::records::Put(candidate,registry,key,{src.package,src.author,"encounter.1",1,{},
                    {bytes.begin(),bytes.end()}});
                candidate.lock=src.lock;
            },[&](SaveLayers& next){recovery.publish(*host,next,startStory);});
            recovery.retire=true;
        }
        const auto& effects=s.at("settlement");
        host->trace<<"story settlement owner="<<src.package<<" fresh="<<fresh<<" effects="<<effects.dump()<<std::endl;
        return {{"fresh",fresh},{"effects",effects}};
    }
    void tick(ChapterHost& h){
        host=&h;
        if(nodes.entries.empty())return;
        story::activeCue=this;
        completions.prune([&](auto id){return h.game->HasActiveContext(id);});
        if(pendingVm && !h.game->HasActiveContext(pendingContext))pendingVm=nullptr;
        if(!node){
            if(vm && !h.game->HasActiveContext(context))vm=nullptr;
            if(!vm)try{recovery.observe(h,nodes);}
            catch(const std::exception& e){h.trace<<"story recovery unavailable: "<<e.what()<<std::endl;}
            return;
        }
        try{
            if(!h.game->HasActiveContext(context)){
                std::size_t unused{};
                complete(false,unused);
                return;
            }
            if(h.game->TopId()!=context)return;
            if(room && !combat)cueBusy=StoryCueBusy(h,node->owner);
            if(cueBusy)return;
            if(!request && !combat)return;
            const auto& s=node->program.at(pc);
            const auto state=h.application_states->CurrentStateId();
            if(combat){
                const auto result=h.application_states->LastCombatResult();
                if(result.sequence==before && state==3u)return;
                story::Require(result.sequence==before+1 && state==1u && result.result<=2,"unexpected battle exit");
                clearBattle();
                const auto branch=result.result==1?"win":result.result==0?"loss":"escape";
                outcome=branch;
                if(scriptedTest && !baseline.is_null()){
                    const auto actual=snapshot();
                    h.trace<<"story isolation after="<<actual.dump()<<" unchanged="<<(actual==baseline)<<std::endl;
                }
                const auto grant=settle(s);
                event("battle.end",{{"result",branch},{"settlement",grant}});
                pc=node->labels.at(story::Name(s.at(branch)));
                h.trace<<"story node result="<<branch<<" next="<<pc<<" restored="<<story::Json(h.players.CombatFormation().temporary_roles)<<std::endl;
                return;
            }
            if(state!=1u)return;
            request=false;
            if(revision!=contentRevision){abort=true;return;}
            if(s.at("op")=="battle"){start(s);return;}
            if(s.at("op")=="camera" || s.at("op")=="actor"){
                PlayStoryCue(h,node->owner,s);
                cueBusy=StoryCueBusy(h,node->owner);
                ++pc;return;
            }
            if(s.at("op")=="room"){
                story::Require(!room,"nested room");
                EnterStoryRoom(h,node->owner,story::Name(s.at("key")));room=true;
            }else{
                story::Require(room && s.at("op")=="leave","unexpected room exit");
                LeaveStoryRoom(h,node->owner);room=false;
            }
            h.trace<<"story node step="<<pc<<" op="<<s.at("op")<<std::endl;
            ++pc;
        }catch(const std::exception& e){
            h.trace<<"story node operation failed: "<<e.what()<<std::endl;
            if(scriptedTest && !baseline.is_null() && h.inventory)
                h.trace<<"story isolation error="<<snapshot().dump()<<" unchanged="<<(snapshot()==baseline)<<std::endl;
            cleanup();abort=true;request=cueBusy=false;
        }
    }
};
StoryNodes::StoryNodes():state(std::make_unique<State>()){}
StoryNodes::~StoryNodes()=default;
bool StoryNodes::tick(ChapterHost& h,bool scriptedTest,const std::filesystem::path& root){
    state->recovery.root=root;
    state->scriptedTest=scriptedTest;state->tick(h);return state->vm!=nullptr;
}
}
