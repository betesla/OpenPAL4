#include "mount_contract.h"
#include "core/mods/room_file.h"
#include "core/mods/actorfx_contract.h"
#include "app/mods/locomotion_plan.h"
#include "app/mods/field_services.h"
#include "core/mods/directional_file.h"
#include "core/mods/point_file.h"
#include "core/mods/frame_control_file.h"
#include "core/mods/interaction_contract.h"
#include "core/mods/focus_file.h"
#include "core/mods/navigation_file.h"
#include "core/mods/controller_policy_file.h"
#include "core/mods/presentation_files.h"
#include "core/mods/combat_hud_file.h"
#include "core/mods/database_contract.h"
#include "core/mods/combat_policy_file.h"
#include "core/combat/combat_rate.h"
#include "core/combat/formation_control.h"
#include "core/extensions/presentation/story_clock.h"
#include "core/mods/gameplay_contract.h"
#include "core/mods/field_service_file.h"
#include "core/mods/story_patch.h"
#include "core/mods/story_actions.h"
#include "core/mods/story_nodes.h"
#include "core/mods/content_registry.h"
#include "core/mods/display_contract.h"
#include "core/mods/quality_contract.h"
#include "core/mods/view_spec.h"
#include "core/mods/camera_director.h"
#include "core/mods/camera_input.h"
#include "core/mods/view_layers.h"
#include "ui_system.h"
#include "party_load.h"
#include "battle_contract.h"
#include "core/mods/formation_contract.h"
#include "core/mods/scene_control.h"
#include "core/mods/presentation_pack.h"
#include "scene_timeline.h"
#include <algorithm>

namespace pal4::mods {
namespace {
void ValidateStory(const Json& lock,const Library& library,const Party& party) {
    story::Patches patches;
    story::Actions actions;
    story::Nodes nodes;
    story::Registry catalog;
    const auto& resources=lock.at("resources");
    std::size_t total=0,sourceCount=0,sourceBytes=0;
    for(const auto& [key,selected]:resources.items()) {
        if(key.starts_with("stream/script-source/"))
            fail("story.module",selected.get<std::string>(),key,"Script source must be inline");
        if(key.starts_with("vfs/script-source/")){
            const auto owner=selected.get<std::string>();
            const auto& pkg=library.at(owner);
            const auto& m=pkg.manifest;
            const auto& caps=m.at("requires").at("capabilities");
            auto has=[&](const char* cap){return caps.is_array() && std::find(caps.begin(),caps.end(),cap)!=caps.end();};
            if(pkg.verified_signer.empty() || m.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               !has("vk.story.module@1") || !has("vk.save.branch@1") || !has("vk.resource.overlay@1"))
                fail("story.trust",owner,key,"Source requires signed module, overlay and private branch");
            auto stem=key.substr(sizeof("vfs/script-source/")-1);
            if(!stem.ends_with(".as"))fail("story.module",owner,key,"Expected .as module");
            stem.resize(stem.size()-3);
            if(stem.empty() || stem.size()>64 || stem.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=stem.npos)
                fail("story.module",owner,key,"Invalid module name");
            if(resources.contains("vfs/"+stem+".csb") || resources.contains("stream/"+stem+".csb"))
                fail("story.overlay",owner,key,"Cannot replace the same module with source and CSB");
            const auto& source=pkg.files.at(m.at("resources").at(key).get<std::string>());
            if(source.empty() || source.size()>(768u<<10) || source.find('\0')!=source.npos ||
               ++sourceCount>64 || (sourceBytes+=source.size())>(6u<<20))
                fail("story.module",owner,key,"Invalid signed source or module budget exceeded");
            continue;
        }
        if(key=="network/room"){
            const auto owner=selected.get<std::string>();const auto& pkg=library.at(owner);
            if(pkg.verified_signer.empty())fail("room.trust",owner,key,"Unsigned room");
            try{
                room::contract(pkg.manifest,lock,owner);
                const auto& text=pkg.files.at(pkg.manifest.at("resources").at(key).get<std::string>());
                if(text.size()>8192)throw std::invalid_argument("Room specification too large");
                room::validate(Json::parse(text));
            }catch(const std::exception& e){fail("room.invalid",owner,key,e.what());}
            continue;
        }
        if(key=="camera/director" || key=="camera/input"){
            const auto owner=selected.get<std::string>();const auto& pkg=library.at(owner);
            const auto& m=pkg.manifest;const auto& caps=m.at("requires").at("capabilities");
            const std::string cap=key=="camera/director"?"vk.camera.director@1":"vk.camera.input@1";
            if(pkg.verified_signer.empty() || m.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               !caps.is_array() || std::find(caps.begin(),caps.end(),cap)==caps.end())
                fail("camera.trust",owner,key,"Expected signed locked camera capability");
            const auto& text=pkg.files.at(m.at("resources").at(key).get<std::string>());
            try{if(key=="camera/director"){
                    const auto parsed=CameraDirector::Parse(text);
                    const auto setting=[&](const std::string& name,const char* type){
                        if(name.empty())return;
                        if(!m.contains("settings") || !m.at("settings").contains(name) ||
                           m.at("settings").at(name).value("type",std::string{})!=type)
                            throw std::invalid_argument("camera setting type does not match");
                    };
                    setting(parsed.speedSetting,"int");setting(parsed.obstaclesSetting,"bool");
                    if(!parsed.helpSetting.empty()){
                        setting(parsed.helpSetting,"int");
                        const auto& seconds=lock.at("settings").at(owner).at(parsed.helpSetting);
                        if(seconds<0 || seconds>30)throw std::invalid_argument("camera help must be 0..30 seconds");
                    }
                } else {const auto parsed=CameraInput::Parse(text,false);
                    if(!m.contains("settings") || !m.at("settings").contains(parsed.setting) ||
                       m.at("settings").at(parsed.setting).value("type",std::string{})!="bool")
                        throw std::invalid_argument("camera unlimitedSetting must identify a bool setting");}}
            catch(const std::exception& e){fail("camera.invalid",owner,key,e.what());}
            continue;
        }
        const bool program=key.starts_with("story/actions/");
        const bool node=key.starts_with("story/nodes/");
        const bool content=key.starts_with("story/content/");
        if(key.starts_with("render/quality/")){
            const auto owner=selected.get<std::string>();
            const auto& file=library.at(owner);
            if(file.verified_signer.empty())fail("quality.trust",owner,key,"Unsigned quality policy");
            try{
                const auto& caps=file.manifest.at("requires").at("capabilities");
                quality::require(caps.is_array() && std::find(caps.begin(),caps.end(),"vk.render.quality@1")!=caps.end());
                if(key=="render/quality/viewport")
                    quality::require(std::find(caps.begin(),caps.end(),"vk.ui.viewport@1")!=caps.end());
                const auto& doc=file.files.at(file.manifest.at("resources").at(key).get<std::string>());
                quality::Policy p;
                quality::parse(p,key,parse_json(doc,key),lock.at("settings").value(owner,Json::object()),owner,resources);
            }catch(const std::exception& e){fail("quality.invalid",owner,key,e.what());}
            continue;
        }
        const bool viewLayer=key.starts_with("camera/layer/") || key.starts_with("outfit/layer/") ||
                             key.starts_with("pose/layer/") || key.starts_with("outfit/slot/") ||
                             key=="travel/presentation";
        if(key=="control/scene" || key=="view/modal" || key=="view/observer" || key=="render/display" || viewLayer){
            const auto& file=library.at(selected.get<std::string>());
            if(file.verified_signer.empty())fail("view.trust",selected.get<std::string>(),key,"Unsigned display or view policy");
            const auto& text=file.files.at(file.manifest.at("resources").at(key).get<std::string>());
            try{
                if(key=="render/display")DisplayPolicy::Parse(parse_json(text,key));
                else if(viewLayer){
                    ValidateViewLayer(key,text);
                    if(key=="travel/presentation"){
                        if(!resources.contains("view/modal"))throw std::invalid_argument("Requires view/modal schema 2");
                        const auto& modal=library.at(resources.at("view/modal").get<std::string>());
                        const auto& data=modal.files.at(modal.manifest.at("resources").at("view/modal").get<std::string>());
                        if(ReadView("view/modal",data).at("schema")<2)
                            throw std::invalid_argument("Requires view/modal schema 2");
                    }
                }else{
                    const auto view=key=="control/scene"?ReadSceneControl(text):ReadView(key,text);
                    if(key=="control/scene" || view.at("schema")==3){
                        const auto api=key=="control/scene"?"scene.control":key=="view/modal"?"travel.sample":"camera.provider";
                        const auto& providers=lock.at("providers").at(api);
                        const auto& offer=file.manifest.at("provides").at(api);
                        const auto& method=offer.at("structured").at(view.at("director").get<std::string>());
                        if(std::find(providers.begin(),providers.end(),selected)==providers.end() ||
                           !matches(offer.at("version").get<std::string>(),"^1.0.0") ||
                           method.at("input")!="json" || method.at("output")!="json")
                            throw std::invalid_argument("Missing signed structured view provider");
                    }
                }
            }catch(const std::exception& e){fail("view.invalid",selected.get<std::string>(),key,e.what());}
            continue;
        }
        if(!program && !node && !content && !key.starts_with("story/patch/"))continue;
        auto owner=selected.get<std::string>();
        const auto& file=library.at(owner);
        const auto& manifest=file.manifest;
        if(file.verified_signer.empty() || manifest.at("id")!=owner ||
           manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
            fail("story.trust",owner,key,"Expected a signed locked patch");
        const auto& text=file.files.at(manifest.at("resources").at(key).get<std::string>());
        if(text.size()>65536 || (total+=text.size())>(1u<<20))
            fail("story.limit",owner,key,"Story resource budget exceeded");
        try {
            const auto doc=parse_json(text,key);
            if(node)nodes.add(owner,key,doc);
            else if(content)catalog.add(owner,doc);
            else if(program){
                const auto& action=actions.add(owner,key,doc);
                ValidateAction(lock,library,owner,action.start);
                ValidateAction(lock,library,owner,action.cancel);
                const auto& providers=lock.at("providers").at("story.actions");
                const auto& api=manifest.at("provides").at("story.actions");
                const auto& methods=api.at("methods");
                if(std::find(providers.begin(),providers.end(),owner)==providers.end() ||
                   !matches(api.at("version").get<std::string>(),"^1.0.0") ||
                   std::find(methods.begin(),methods.end(),action.receipt)==methods.end())
                    throw std::invalid_argument("story receipt method unavailable");
            }else patches.add(owner,key,doc);
        }
        catch(const std::exception& e){fail("story.invalid",owner,key,e.what());}
    }
    try{nodes.validateLinks();}
    catch(const std::exception& e){fail("story.invalid","","story/nodes",e.what());}
    for(const auto& node:nodes.entries)for(const auto& step:node.program) {
        if(step.contains("portrait")){
            const auto image="vfs/portraits/"+step.at("portrait").get<std::string>()+".png";
            if(!resources.contains(image) || resources.at(image)!=node.owner)
                fail("story.missing",node.owner,image,"Expected an owner-local portrait");
            const auto& package=library.at(node.owner);
            try{
                const auto& data=package.files.at(package.manifest.at("resources").at(image).get<std::string>());
                (void)story::PortraitSize(data);
            }catch(const std::exception& error){fail("story.invalid",node.owner,image,error.what());}
        }
        const auto op=step.at("op").get<std::string>();
        if(op=="await" && step.value("source","event")=="event"){
            const auto& m=library.at(node.owner).manifest;
            if(!m.contains("events") || !m.at("events").contains("story.await"))
                fail("story.listener",node.owner,node.key,"await requires an owner story.await event handler");
        }
        if(op!="room" && op!="battle")continue;
        if(op=="battle")for(const auto& id:story::EncounterFormation(step).guests)
            if(!party.find(id))fail("story.missing",node.owner,node.key,"participants: unknown guest "+id);
        const auto& table=op=="room"?catalog.rooms:catalog.enemies;
        if(!table.contains({node.owner,step.at("key").get<std::string>()}))
            fail("story.missing",node.owner,node.key,"Unresolved owner-local "+op+" reference");
    }
    auto checkOverlay=[&](const std::string& module) {
        std::string name=module;
        for(auto& c:name)if(c>='A' && c<='Z')c=char(c-'A'+'a');
        if(resources.contains("vfs/script-source/"+name+".as") || resources.contains("vfs/"+name+".csb") || resources.contains("stream/"+name+".csb"))
            fail("story.overlay","",module,"Cannot patch and replace the same script module");
    };
    for(const auto& [module,edits]:patches.modules)checkOverlay(module);
    for(const auto& node:nodes.entries)checkOverlay(node.module);
    if(total && (!resources.contains("story/rules") || resources.at("story/rules")!="pal4.base"))
        fail("story.missing","","story/rules","Patches require an active original script policy");
}
}
void ValidateExtensions(const Json& lock, const Library& library) {
    const auto party=LoadParty(lock,library);
    ValidateDatabase(lock,library);
    for (const auto& [path,selected]:lock.at("resources").items()){
        const bool pointer=path=="rules/input/pointer-drive";
        if (!pointer && path!="rules/resources/reserve") continue;
        const auto owner=selected.get<std::string>();
        try {
            const auto& pkg=library.at(owner);
            const auto& manifest=pkg.manifest;
            const auto& caps=manifest.at("requires").at("capabilities");
            const char* needed=pointer?"vk.input.pointer-drive@1":"vk.resources.reserve@1";
            if(pkg.verified_signer.empty() || manifest.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               !caps.is_array() || std::find(caps.begin(),caps.end(),needed)==caps.end())
                throw std::invalid_argument("missing signed capability");
            const auto& raw=pkg.files.at(manifest.at("resources").at(path).get<std::string>());
            if(raw.size()>8192)throw std::invalid_argument("oversized service request");
            const auto doc=parse_json(raw,path);
            if(pointer)CheckPointerDrive(doc);else CheckReadReserve(doc);
        } catch(const std::exception& e){fail("field.invalid",owner,path,e.what());}
    }
    const std::string plan="rules/locomotion/plan";
    if (lock.at("resources").contains(plan)) {
        const auto owner=lock.at("resources").at(plan).get<std::string>();
        try {
            const auto& pkg=library.at(owner);
            const auto& m=pkg.manifest;
            const auto& caps=m.at("requires").at("capabilities");
            if (pkg.verified_signer.empty() || m.at("digest")!=lock.at("packages").at(owner).at("digest") ||
                !caps.is_array() || std::find(caps.begin(),caps.end(),"vk.actor.locomotion@1")==caps.end())
                throw std::invalid_argument("missing signed locomotion capability");
            const auto& raw=pkg.files.at(m.at("resources").at(plan).get<std::string>());
            CheckLocomotion(parse_json(raw,plan),lock.at("settings").at(owner));
        } catch(const std::exception& e){fail("movement.plan",owner,plan,e.what());}
    }
    actorfx::Bindings bindings;
    for(const auto& [path,id]:lock.at("resources").items()){
        if(!path.starts_with("rules/actorfx/"))continue;
        const auto owner=id.get<std::string>();
        try {
            const auto& pkg=library.at(owner);
            const auto& manifest=pkg.manifest;
            if(pkg.verified_signer.empty() || manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
                throw std::invalid_argument("unsigned character binding");
            const auto& text=pkg.files.at(manifest.at("resources").at(path).get<std::string>());
            if(text.size()>32768)throw std::invalid_argument("oversized character binding");
            bindings.add(lock.at("resources"),owner,manifest.at("requires").at("capabilities"),parse_json(text,path));
        } catch(const std::exception& e){fail("actorfx.binding",owner,path,e.what());}
    }
    combatPolicy::Builder policies;
    for(const auto& [path,id]:lock.at("resources").items()){
        if(!path.starts_with("rules/combat-policy/"))continue;
        const auto owner=id.get<std::string>();
        try{
            const auto& pkg=library.at(owner);
            const auto& m=pkg.manifest;
            const auto& caps=m.at("requires").at("capabilities");
            combatPolicy::check(!pkg.verified_signer.empty() && m.at("digest")==lock.at("packages").at(owner).at("digest") &&
                caps.is_array() && std::find(caps.begin(),caps.end(),"vk.combat.policy@1")!=caps.end(),"unverified combat policy");
            const auto& text=pkg.files.at(m.at("resources").at(path).get<std::string>());
            combatPolicy::check(text.size()<=32768,"combat policy is too large");
            policies.add(lock,owner,parse_json(text,path));
        }catch(const std::exception& e){fail("combat.policy",owner,path,e.what());}
    }
    ValidateCombatRates(lock,library);
    ValidateFormationControl(lock,library);
    ValidateInteractions(lock,library);
    for(const char* key:{presentation_files::fonts,presentation_files::skip}){
        const auto& mapping=lock.at("resources");
        if(!mapping.contains(key))continue;
        const auto owner=mapping.at(key).get<std::string>();
        const auto& file=library.at(owner);
        try{
            const bool fonts=std::string_view(key)==presentation_files::fonts;
            const auto& caps=file.manifest.at("requires").at("capabilities");
            const auto cap=fonts?"vk.ui.typography@1":"vk.presentation.skip@1";
            presentation_files::require(!file.verified_signer.empty()&&file.manifest.at("digest")==lock.at("packages").at(owner).at("digest")&&
                caps.is_array()&&std::find(caps.begin(),caps.end(),cap)!=caps.end(),"missing signed presentation capability");
            const auto& raw=file.files.at(file.manifest.at("resources").at(key).get<std::string>());
            const auto doc=parse_json(raw,key);
            if(!fonts){presentation_files::ParseSkip(doc);continue;}
            const auto faces=presentation_files::ParseFonts(doc,lock.at("settings").at(owner));
            for(auto& [name,face]:faces)if(!face.file.empty()){
                for(const char* prefix:{"stream/","vfs/"}){
                    const auto path=prefix+face.file;
                    if(mapping.contains(path))
                        presentation_files::require(!library.at(mapping.at(path).get<std::string>()).verified_signer.empty(),"unsigned font source");
                }
            }
        }catch(const std::exception& e){fail("presentation.invalid",owner,key,e.what());}
    }
    for(const char* key:{"presentation/dialogue-clock","presentation/story-clock"}){
        const auto& resources=lock.at("resources");
        if(!resources.contains(key))continue;
        const auto owner=resources.at(key).get<std::string>();
        const auto& file=library.at(owner);
        try{
            if(file.verified_signer.empty() || file.manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
                throw std::invalid_argument("Missing signed clock provider");
            const auto clock=pal4::presentation::ReadStoryClock(key,file.files.at(file.manifest.at("resources").at(key).get<std::string>()));
            if(!clock.enabledSetting.empty() && !lock.at("settings").at(owner).at(clock.enabledSetting).is_boolean())
                throw std::invalid_argument("dialogue enabledSetting must refer to a boolean");
            if(!clock.enabledAction.empty())ValidateAction(lock,library,owner,clock.enabledAction);
        }catch(const std::exception& e){fail("presentation.clock",owner,key,e.what());}
    }
    ValidateGameplay(lock,library,party);
    ValidateStory(lock,library,party);
    field::Policy fieldServices;
    try{
        fieldServices=field::Read(lock,[&](const std::string& key,const std::string& owner){
            const auto& file=library.at(owner);
            const auto& caps=file.manifest.at("requires").at("capabilities");
            const auto has=[&](const char* cap){return caps.is_array() && std::find(caps.begin(),caps.end(),cap)!=caps.end();};
            if(file.verified_signer.empty() || file.manifest.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               !has(key=="skills/respec"?"vk.skills.respec@1":"vk.trade.catalog@1") ||
               (!key.starts_with("trade/supply/") && !has("vk.save.branch@1")))
                throw std::invalid_argument("missing signed field service, capability or private branch: "+owner+" "+key);
            return file.files.at(file.manifest.at("resources").at(key).get<std::string>());
        });
    }catch(const std::exception& e){fail("field.invalid","","trade/catalog or skills/respec",e.what());}
    ValidatePanels(lock,library);
    ValidatePresentationPack(lock,library);
    try{
        const auto read=[&](const std::string& key,const std::string& owner){
            const auto& file=library.at(owner);
            if(file.verified_signer.empty() || file.manifest.at("digest")!=lock.at("packages").at(owner).at("digest"))
                throw std::invalid_argument("missing signed frame control: "+owner);
            return file.files.at(file.manifest.at("resources").at(key).get<std::string>());
        };
        const auto gates=controls::Read(lock,read);
        for(std::size_t i=0;i<gates.size();++i){
            const auto& rule=gates.rule(i);
            for(auto& mode:fieldServices.catalog.modes)
                if(rule.binding.text()=="Ctrl+"+std::to_string(mode.digit))
                    throw std::invalid_argument("conflicting field trade chord and "+rule.name()+"; rebind in profile settings");
            if(fieldServices.respec.schools && rule.binding.text()=="R")
                throw std::invalid_argument("conflicting skill refund key R and "+rule.name()+"; rebind in profile settings");
        }
        (void)focus::Read(lock,read);
        (void)input::ReadController(lock,[&](const std::string& key,const std::string& owner){
            const auto& caps=library.at(owner).manifest.at("requires").at("capabilities");
            if(!caps.is_array() || std::find(caps.begin(),caps.end(),"vk.input.controller@1")==caps.end())
                throw std::invalid_argument("controller policy requires vk.input.controller@1: "+owner);
            return read(key,owner);
        });
        const auto paths=navigation::Read(lock,[&](const std::string& key,const std::string& owner){
            const auto& caps=library.at(owner).manifest.at("requires").at("capabilities");
            auto has=[&](const char* cap){return caps.is_array() && std::find(caps.begin(),caps.end(),cap)!=caps.end();};
            if(key=="navigation/click" ? !has("vk.navigation.click@1") :
               (!has("vk.navigation.waypoints@1") || !has("vk.save.branch@1")))
                throw std::invalid_argument("Missing navigation capability or isolated save branch: "+owner);
            return read(key,owner);
        });
        for(const auto& chord:{paths.open,paths.click.toggle})if(chord){
            for(const auto& mode:fieldServices.catalog.modes)
                if(chord->text()=="Ctrl+"+std::to_string(mode.digit))
                    throw std::invalid_argument("Navigation and field trade shortcut conflict: "+chord->text());
            if((fieldServices.respec.schools && chord->text()=="R") || gates.lookup(*chord) || chord->key=="ESCAPE" || chord->text()=="Ctrl+U" ||
               chord->text()=="Ctrl+F10" || (chord->key=="TAB" && lock.at("resources").contains("interaction/leader")))
                throw std::invalid_argument("Navigation shortcut conflicts with an active action: "+chord->text()+"; rebind in settings");
        }
        (void)hud::Read(lock,read);
    }catch(const std::exception& e){fail("controls.invalid","","presentation/controls",e.what());}
    const auto& resources=lock.at("resources");
    if(resources.contains(points::key)){
        const auto owner=resources.at(points::key).get<std::string>();
        try{
            const auto& file=library.at(owner);
            const auto& m=file.manifest;
            const auto& caps=m.at("requires").at("capabilities");
            points::need(!file.verified_signer.empty() && m.at("digest")==lock.at("packages").at(owner).at("digest") &&
                caps.is_array() && std::find(caps.begin(),caps.end(),points::contract)!=caps.end());
            const auto spec=points::parse(file.files.at(m.at("resources").at(points::key).get<std::string>()));
            if(!spec.handler.empty()){
                const auto& providers=lock.at("providers").at(points::api);
                const auto& offer=m.at("provides").at(points::api);
                const auto& method=offer.at("structured").at(spec.handler);
                points::need(std::find(providers.begin(),providers.end(),owner)!=providers.end() &&
                    matches(offer.at("version").get<std::string>(),"^1.0.0") &&
                    method.at("input")=="json" && method.at("output")=="json");
            }
        }catch(const std::exception& e){fail("render.points",owner,points::key,e.what());}
    }
    if(resources.contains(lighting::key)){
        const auto owner=resources.at(lighting::key).get<std::string>();
        try{
            const auto& file=library.at(owner);
            const auto& m=file.manifest;
            const auto& caps=m.at("requires").at("capabilities");
            if(file.verified_signer.empty() || m.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               !caps.is_array() || std::find(caps.begin(),caps.end(),lighting::contract)==caps.end())
                throw std::invalid_argument("missing signed vk.render.sun@1 provider");
            (void)lighting::Parse(file.files.at(m.at("resources").at(lighting::key).get<std::string>()));
        }catch(const std::exception& e){fail("render.sun",owner,lighting::key,e.what());}
    }
    if(resources.contains("control/leader")){
        const auto owner=resources.at("control/leader").get<std::string>();
        try{
            const auto& file=library.at(owner);
            const auto& bytes=file.files.at(file.manifest.at("resources").at("control/leader").get<std::string>());
            if(!party.persistent().contains(owner) || file.verified_signer!=party.persistent().at(owner) ||
               file.manifest.at("digest")!=lock.at("packages").at(owner).at("digest") ||
               bytes.size()>1024 || parse_json(bytes,"control/leader")!=Json{{"schema",1}})
                throw std::invalid_argument("expected own signed persistent party and schema:1");
        }catch(const std::exception& e){fail("party.invalid",owner,"control/leader",e.what());}
    }
    if(resources.contains("combat/formation")){
        const auto id=resources.at("combat/formation").get<std::string>();
        const auto& file=library.at(id);
        try{
            if(file.verified_signer.empty() || file.manifest.at("digest")!=lock.at("packages").at(id).at("digest"))
                throw std::invalid_argument("expected signed locked formation");
            const auto& bytes=file.files.at(file.manifest.at("resources").at("combat/formation").get<std::string>());
            if(bytes.size()>8192)throw std::invalid_argument("formation size");
            const auto rules=ReadFormation(parse_json(bytes,"combat/formation"));
            for(const auto& key:rules.guests)
                if(!party.find(key))throw std::invalid_argument("guests: unknown character "+key);
        }catch(const std::exception& e){fail("formation.invalid",id,"combat/formation",e.what());}
    }
    ValidateBattleFramework(lock,library);
    ValidateScenes(lock,library);
}
void ValidateAction(const Json& lock, const Library& library,
                    const std::string& owner, const std::string& handler) {
    const auto& providers=lock.at("providers");
    if (!providers.contains("ui.actions") ||
        std::find(providers.at("ui.actions").begin(),providers.at("ui.actions").end(),owner)==providers.at("ui.actions").end())
        fail("service.unavailable",owner,"ui.actions","Not an active UI provider");
    const auto& api=library.at(owner).manifest.at("provides").at("ui.actions");
    if (!matches(api.at("version").get<std::string>(),"^1.0.0") || !api.contains("methods") ||
        std::find(api.at("methods").begin(),api.at("methods").end(),handler)==api.at("methods").end())
        fail("service.method",owner,"ui.actions","Unpublished action");
}

void ValidatePanels(const Json& lock, const Library& library) {
    std::map<std::string,std::pair<std::string,std::string>> selected;
    for (const auto& [key,source] : lock.at("resources").items()) {
        if (!key.starts_with("ui/panels/")) continue;
        const auto id=source.get<std::string>();
        const auto& package=library.at(id);
        if (package.verified_signer.empty() ||
            package.manifest.at("digest")!=lock.at("packages").at(id).at("digest"))
            fail("ui.trust",id,key,"Panel must come from the locked signed package");
        const auto& data=package.files.at(package.manifest.at("resources").at(key).get<std::string>());
        if (selected.size()>=16 || data.size()>65536) fail("ui.limit",id,key,"Panel budget exceeded");
        selected.emplace(key,std::pair{id,data});
    }
    if (selected.empty()) return;
    ui::System panels;
    try { panels.Load(selected); }
    catch (const std::exception& e) { fail("ui.invalid","","ui",e.what()); }
    for (const auto& p : panels.Panels())
        for (const auto& c : p.controls)
            ValidateAction(lock,library,p.owner,c.handler);
}
}
