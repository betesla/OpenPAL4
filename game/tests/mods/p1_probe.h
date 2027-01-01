#pragma once
#include "app/mods/dev_provider.h"
#include "app/mods/p0_bridge.h"
#include "app/mods/party_bridge.h"
#include "core/mods/battle_framework.h"
#include "core/mods/party.h"
#include "core/mods/scene_timeline.h"
#include "core/resources/package.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>

namespace p1probe {
using namespace pal4::mods;

inline void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

inline std::int32_t policy(std::string_view method, std::int32_t value) {
    auto reply = Json::parse(DevRequest(Json{{"op","service.call"},{"api","battle.framework"},
        {"owner","probe.first"},{"handler",method},{"value",value}}.dump()));
    if (reply.contains("error")) throw std::runtime_error(reply.at("error").dump());
    return reply.at("result").get<std::int32_t>();
}

inline void run() {
    auto& party = ActiveParty();
    auto members = party.scene();
    require(members.size()==1 && members.front().id=="probe.first:guest" &&
            members.front().model=="107" && members.front().skills==std::vector<std::string>{"cue"},
            "signed load and prior UI receipt must recruit and teach the guest");
    const auto revision = party.revision();
    RefreshParty();
    require(party.revision()==revision,"unchanged refresh reset the guest");

    SceneCatalog scenes;
    for (const auto& [key,file] : SelectedContent("scene/")) scenes.add(key,file.package,file.text);
    std::optional<SceneCommand> command;
    BindSceneActions([&](auto owner,auto handler,auto result){command=scenes.action(owner,handler,result);});
    const auto result = InvokeUiAction("probe.first","accept",7);
    BindSceneActions({});
    require(result==11 && command && command->key=="scene/demo" && command->operation=="play" &&
            command->value==11,"UI receipt did not select the signed scene");
    require(DispatchPartyEvent("scene",1),"scene event failed");
    SceneTimeline timeline(scenes.all().at(command->key),{10,20,30});
    require(timeline.spec().actors.at(0).party==members.front().id,"scene lost party identity");
    require(timeline.advance(1),"timeline unexpectedly complete");
    const auto frame = timeline.frame();
    require(frame.eye==ScenePoint{12,-20,50} && frame.actors.at(0).position==ScenePoint{12,20,30} &&
            frame.actors.at(0).yaw==30 && frame.actors.at(0).clip=="c01","camera or actor interpolation");
    require(DispatchPartyEvent("battle",1),"battle event failed");
    auto snapshot = party.battle();
    auto& guest = snapshot.at(0);
    require(guest.attack==25 && guest.equipment.at("hand")=="blade" &&
            guest.skills==std::vector<std::string>{"cue","scene","bolt"},"equipment or event not projected");

    auto source = GetContent("battle/framework");
    require(source && source->package=="probe.first","battle owner");
    std::set<std::string> calls;
    BattleFramework game(source->text, {
        {guest.id,guest.name,false,guest.hp,guest.max_hp,guest.mp,guest.max_mp,guest.attack,
         guest.defense,guest.speed,guest.skills},
        {"foe","Foe",true,33,33,0,0,3,0,5,{}}
    },[&](std::string_view method,std::int32_t value) {
        calls.emplace(method);
        const auto output = policy(method,value);
        if (method=="initiative") require(output==value+1,"TS initiative");
        if (method=="impact") require(value==30 && output==33,"TS equipment skill impact");
        return output;
    });
    require(game.actor()==0,"wrong starting actor");
    game.auto_turn();
    require(game.outcome()==BattleOutcome::Victory && game.units()[0].mp==7 && game.units()[1].hp==0,
            "TS decision must spend MP and defeat the foe");
    game.commit([&](auto outcome,const auto& units){
        require(outcome==BattleOutcome::Victory,"unexpected result");
        guest.hp=units.at(0).hp;
        guest.mp=units.at(0).mp;
        party.settle(snapshot);
        require(DispatchPartyEvent("victory",1),"victory event failed");
    });
    require(game.committed() && calls==std::set<std::string>{"initiative","choose","impact","settle"},
            "missing framework service callback");
    const auto winner = party.find(guest.id);
    require(winner && winner->mp==7,"victory MP did not reach party");
    // Projected equipment skills follow learned skills, even after a victory.
    require(std::count(winner->skills.begin(),winner->skills.end(),"earned")==1 &&
            std::count(winner->skills.begin(),winner->skills.end(),"bolt")==1,
            "victory skill missing, duplicated or displaced equipment skill");
    std::cout<<"PASS signed-party recruit UI scene timeline equipment TS battle skill settlement\n";
}

inline void seek(pal4::portable::PackageMemberStream& stream,const Json& status) {
    std::string argument, replace;
    for (const auto& [key,phases] : status.at("lock").at("hooks").items()) {
        if (!key.starts_with("@engine/native::")) continue;
        if (key.ends_with(".arg0(i32)->i32") && phases.at("before")==Json::array({"probe.first/seekOffset"}))
            argument=key;
        if (key.ends_with(".replace(i32)->i32") && phases.at("replace")==Json::array({"probe.first/seekFails"}))
            replace=key;
    }
    require(!argument.empty() && !replace.empty(),"missing signed Seek channels");
    // These are real calls into package.cpp, never synthetic engine.call receipts.
    stream.Seek(71337);
    require(stream.Position()==71348,"native argument or failed replacement fallback");
    stream.Seek(71338);
    require(stream.Position()==71338,"native argument changed an unrelated offset");
    stream.Seek((9ull<<30)-1);
    require(stream.Position()==(9ull<<30)-1,"native i32 hook truncated a 64-bit position");
    const auto now = Json::parse(DevRequest(R"({"op":"status"})"));
    require(now.at("engineFailures").contains(replace) && !now.at("engineFailures").contains(argument),
            "native replacement was not quarantined independently");
    std::cout<<"PASS native Seek(71337)->71348, throwing replace fallback, 64-bit original\n";
}

inline void disabled(pal4::portable::PackageMemberStream& stream) {
    require(ActiveParty().scene().empty() && !ActiveParty().find("probe.first:guest") &&
            SelectedContent("party/").empty() && SelectedContent("scene/").empty() &&
            !GetContent("battle/framework"),"P1 data leaked after unloading");
    bool missing = false;
    try { (void)policy("impact",30); } catch (const std::exception&) { missing=true; }
    require(missing,"P1 provider survived unload");
    stream.Seek(71337);
    require(stream.Position()==71337,"native Seek hook survived unload");
    std::cout<<"PASS party scene battle service native unload\n";
}
} // namespace p1probe
