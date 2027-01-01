#include "p0_bridge.h"
#include "app/mods/player_commands.h"
#include "app/mods/wardrobe_panel.h"
#include "core/mods/interaction_contract.h"
#include "core/mods/directional_file.h"
#include "core/mods/frame_control_file.h"
#include "core/mods/focus_file.h"
#include "core/extensions/presentation/story_clock.h"
#include "core/mods/navigation_file.h"
#include "core/mods/controller_policy_file.h"
#include "core/mods/combat_hud_file.h"
#include "dev_provider.h"
#include "core/mods/field_service_file.h"
#include "core/mods/battle_director.h"
#include "core/mods/party.h"
#include "core/mods/scene_timeline.h"
#include "core/mods/story_actions.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace pal4::mods {
using Json = nlohmann::json;
bool ReadMountedInteractions(interaction::Rules& result){
    interaction::Rules parsed;
    bool any=false;
    for(auto key:interactionKeys)if(auto file=GetContent(key)){
        ReadInteraction(parsed,key,Json::parse(file->text));
        any=true;
    }
    result=std::move(parsed);
    return any;
}
namespace wardrobe {
namespace {
Json PanelRequest(const Json& request){
    auto reply=Json::parse(DevRequest(request.dump()));
    if(reply.contains("error"))throw std::runtime_error(reply.at("error").dump());
    return reply;
}
}
std::optional<std::filesystem::path> PanelRoot(std::string_view owner,std::string_view handler){
    auto entry=GetContent("wardrobe/entry");
    if(!entry || entry->package!=owner)return {};
    const auto descriptor=Json::parse(entry->text);
    if(descriptor.value("schema",0)!=1 || descriptor.value("action",std::string{})!="open" ||
       descriptor.value("handler",std::string{})!=handler)return {};
    const auto info=PanelRequest({{"op","wardrobe.panel.root"}});
    return std::filesystem::u8path(info.at("root").get<std::string>());
}
std::string DispatchPanelAction(const PanelEvent& event){
    Json request={{"op","wardrobe.panel.action"}};
    switch(event.action){
    case PanelAction::layer:
    case PanelAction::remove_part:
    case PanelAction::try_on:{
        const auto& c=event.candidate;
        request["action"]=event.action==PanelAction::layer?"layer":event.action==PanelAction::remove_part?"remove":"preview";request["revision"]=event.revision;
        request["candidate"]={{"package",c.package},{"actor",c.actor},{"digest",c.digest},
                              {"signer",c.signer},{"keys",c.keys}};
        break;
    }
    case PanelAction::save:request["action"]="save";break;
    case PanelAction::restore:request["action"]="restore";break;
    case PanelAction::close:request["action"]="close";break;
    case PanelAction::none:throw std::invalid_argument("empty wardrobe action");
    }
    auto response=PanelRequest(request);
    return "action="+request.at("action").get<std::string>()+" result="+response.dump();
}
} // namespace wardrobe
hud::Layout hud::Mounted(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    return hud::Read(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale combat HUD: "+owner);
        return value->text;
    });
}
lighting::Light lighting::Mounted(){
    const auto source=GetContent(lighting::key);
    return source?lighting::Parse(source->text):lighting::Light{};
}
input::ControllerPolicy input::MountedController(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    return input::ReadController(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale controller policy: "+owner);
        return value->text;
    });
}
navigation::Policy navigation::Mounted(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    return navigation::Read(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale navigation policy: "+owner);
        return value->text;
    });
}
bool ReadDialogueSwitch(const TextContent& selected,std::string_view setting){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    const auto& lock=status.at("lock");
    if(!status.value("active",false) || status.at("generation")!=selected.generation ||
       lock.at("resources").at("presentation/dialogue-clock")!=selected.package)
        throw std::runtime_error("stale dialogue clock: "+selected.package);
    return lock.at("settings").at(selected.package).at(std::string(setting)).get<bool>();
}
focus::Policy focus::Mounted(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    return focus::Read(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale focus policy: "+owner);
        return value->text;
    });
}
controls::Gates controls::Mounted(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    return controls::Read(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale frame controls: "+owner);
        return value->text;
    });
}
field::Policy field::Mounted(){
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    if(!status.value("active",false))return {};
    auto policy=field::Read(status.at("lock"),[&](const std::string& key,const std::string& owner){
        const auto value=GetContent(key);
        if(!value || value->package!=owner || value->generation!=status.at("generation"))
            throw std::runtime_error("stale field service: "+owner);
        return value->text;
    });
    if(const auto file=GetContent("battle/director")){
        if(file->generation!=status.at("generation")) throw std::runtime_error("stale battle lessons");
        policy.lessons=director::parse(Json::parse(file->text)).spells;
    }
    return policy;
}
std::map<std::string,TextContent> SelectedContent(std::string_view prefix) {
    const auto status=Json::parse(DevRequest(R"({"op":"status"})"));
    std::map<std::string,TextContent> result;
    if (!status.value("active",false)) return result;
    for (const auto& [key,owner]:status.at("lock").at("resources").items()) {
        if (!key.starts_with(prefix)) continue;
        auto content=GetContent(key);
        if (!content || owner!=content->package || status.at("generation")!=content->generation)
            throw std::runtime_error("Active resource changed during enumeration");
        result.emplace(key,std::move(*content));
    }
    return result;
}

std::optional<std::int32_t> InvokeUiAction(std::string_view owner, std::string_view handler,
                                          std::int32_t value) noexcept {
    try {
        const auto reply=Json::parse(DevRequest(Json{{"op","ui.action"},{"owner",owner},
                                                  {"handler",handler},{"value",value}}.dump()));
        if (!reply.contains("error")) {
            const auto result = reply.at("result").get<std::int32_t>();
            ActiveParty().receipt(owner,handler,result);
            SceneAction(owner,handler,result);
            story::Signal(contentRevision,owner,handler,result);
            focus::current.receipt(owner,handler,result);
            pal4::presentation::dialogueGate.receipt(owner,handler,result,contentRevision);
            return result;
        }
    } catch (...) {}
    return {};
}
}
