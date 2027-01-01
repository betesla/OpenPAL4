#pragma once
#include "mods.h"

namespace pal4::mods {
// Reserved host contracts cannot be invented by a profile. Device flags
// remain negotiated separately. Do not add unused capabilities to old locks.
inline const Json& capabilities(){
    static const Json table=[]{
        Json rows=Json::object();
        auto add=[&](std::string id,const char* phase,const char* access,const char* lifetime,int budget,int version=1){
            rows["vk."+id+"@"+std::to_string(version)]={{"version",version},{"thread","main"},{"phase",phase},{"access",access},
                                {"lifetime",lifetime},{"budget",budget},{"optionalFallback","skip"}};
        };
        add("actor.locomotion","scene","kinematics","generation",1);
        add("actorfx.skin","render","material-atlas","generation",32);
        add("actorfx.cloth","render","pose-cache","generation",32);
        add("resource.overlay","mount","vfs","generation",4096);
        add("scope","event","snapshot+commands","generation",64);
        add("story.anchor","mount","literal-selector","chapter",64);
        add("story.await","cue","branch","operation",512);
        add("scene.director","scene","commands","scene",1);
        add("scene.audio_gain","scene","independent-gain","scene",1);
        add("layer.namespaces","commit","owner","save",1);
        add("view.layers","sample","declarative","generation",1);
        add("trial","install","read-only","package",32);
        add("encounter.begin","battle","private-roster","operation",5);
        add("encounter.settle","battle","private-receipt","save",1);
        add("checkpoint.publish","cue","reentry","save",1);
        add("checkpoint.migrate","load","schema","save",1);
        add("story.compose","mount","before-around-after","chapter",64);
        add("story.wait","cue","typed-source","operation",1);
        add("actor.resolve","scene","snapshot","context",96);
        add("pose.sample","scene","sampleBatch","frame",32);
        add("visibility.lease","scene","presentation","scene",32);
        add("input.action","input","mapping","generation",32);
        add("camera.provider","sample","director","generation",1);
        add("camera.director","sample","camera-composition","generation",1);
        add("camera.input","input","camera-distance","generation",1);
        add("viewport.request","sample","projection","frame",1);
        add("scene.patch","scene","tracks","scene",32);
        add("fx.emit","scene","geometry","scene",1);
        add("travel.sample","sample","director","journey",1);
        add("travel.handoff","travel","observe","journey",1);
        add("outfit.slot","scene","assembly","generation",1);
        add("pose.layer","sample","presentation","generation",1);
        add("combat.formation","battle","native-roster","battle",6);
        add("party.persist","save","private-record","save",1024);
        add("party.recruit","battle","signed-invitation","save",2);
        add("party.market","commit","private-trade","save",1);
        add("battle.timeline","battle","policy","turn",128);
        add("battle.director","battle","structured","battle",48);
        add("battle.link","battle","joint-action","turn",2);
        add("scene.control","input","director","scene",1);
        add("scene.ray","input","query","frame",1);
        add("scene.navigation","scene","path","scene",1);
        add("scene.flight","scene","lease","scene",1);
        add("wardrobe.assets","mount","consented-assets","generation",1);
        add("wardrobe.texture","mount","actor-dictionary","generation",32<<20);
        add("ui.layers","presentation","document","generation",1);
        add("ui.layout","presentation","control","generation",1);
        add("ui.feedback","input","panel-receipt","generation",1);
        add("voice.route","dialogue","lookup","generation",1);
        add("movie.source","presentation","source","movie",1);
        add("rules.database","mount","typed-fields","chapter",4096);
        add("rules.database","mount","typed-ordered-fields","chapter",24576,2);
        add("rules.bulk","mount","typed-bulk-ordered","chapter",32768);
        add("story.module","mount","signed-source","chapter",64);
        add("save.routing","launch","isolated-empty","profile",1);
        add("save.branch","launch","isolated-directory","profile",1);
        add("trade.catalog","scene","trade","generation",1024);
        add("skills.respec","scene","skill-menu","generation",5);
        add("interaction","chapter","typed-commands","chapter",3);
        add("navigation.click","scene","ground-guidance","generation",1);
        add("input.pointer-drive","scene","pointer-gesture","generation",1);
        add("resources.reserve","mount","bounded-read","generation",1);
        add("input.controller","scene","controller-context","generation",1);
        add("navigation.waypoints","scene","conditioned-transit","generation",4096);
        add("combat.lineup","battle","roster-selection","battle",6);
        add("presentation.advance","dialogue","normal-confirm","page",1);
        add("presentation.controls","scene","visibility-clock","generation",64);
        add("presentation.capture","scene","frame-export","frame",8);
        add("render.sun","scene","directional-query-or-raster","generation",1);
        add("render.points","scene","bounded-local-radiance","frame",4);
        add("render.quality","mount","signed-device-options","generation",3);
        add("ui.viewport","mount","responsive-controls","generation",1);
        add("presentation.focus","presentation","window-audio","generation",2);
        add("combat.hud","battle","actor-projection","frame",12);
        add("combat.rate","battle","simulation","generation",4);
        add("combat.rate.persist","input","signed-setting","generation",4);
        add("presentation.pacing","scene","simulation","generation",2);
        add("presentation.skip","scene","confirmed-simulation","generation",1);
        add("ui.typography","mount","typed-font-faces","generation",1);
        add("battle.snapshot","battle","tactical","turn",128);
        add("battle.effects","battle","status","battle",128);
        add("party.content","commit","private-items","save",1024);
        add("world.spawns","scene","instances","save",512);
        add("battle.rewards","battle","receipt","save",64);
        add("combat.policy","battle","declarative","chapter",16);
        add("growth.layers","commit","projection","save",16384);
        add("network.room","consent","private-tls","session",8);
        add("trace","debug","read-only","generation",64);
        return rows;
    }();
    return table;
}
} // namespace pal4::mods
