#include "core/session/controller_motion.h"
#include "core/session/game_session.h"
#include "core/characters/pal_actor_control.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace pal4::portable;
namespace {
void Check(bool v){if(!v)throw std::runtime_error("chapter controller motion contract");}
void Word(std::string& b,std::uint32_t v){for(unsigned n=0;n<32;n+=8)b+=static_cast<char>(v>>n);}
void Text(std::string& b,std::string_view s){Word(b,static_cast<std::uint32_t>(s.size()));b+=s;}
using Field=std::pair<std::string,unsigned>;
std::vector<Field> Fields(){
    std::vector<Field> f{{"ID",1},{"ROLE_ID",1},{"CA_LEVEL",1},{"CA_EXPERIENCE",1}};
    for(const auto* n:{"CA_MAX_HP","CA_ADDITIONAL_RAGE","CA_MAX_MP","CA_PHYSICAL","CA_TOUGHNESS","CA_SPEED","CA_LUCKY","CA_WILL","EFE_WATER","EFE_FIRE","EFE_THUNDER","EFE_AIR","EFE_EARTH"})f.emplace_back(n,1);
    for(const auto* suffix:{"ADDITIONAL","EXTRACT","REACT"})for(const auto* c:{"PHYSICAL","WATER","FIRE","THUNDER","AIR","EARTH"})f.emplace_back(std::string("CA_ATTACK_")+c+"_"+suffix,std::string_view(suffix)=="ADDITIONAL"?1:3);
    for(const auto* n:{"CA_ADDITIONAL_CRITICAL","CA_FEND_OFF","CA_ADDITIONAL_HITTING","CA_PAY_FOR_SPARE"})f.emplace_back(n,3);
    return f;
}
RoleCatalog Roles(){std::string b="P4RL";Word(b,1);Word(b,4);Word(b,50);const auto fields=Fields();
    for(unsigned i=0;i<4;++i){Word(b,i);Text(b,"ROLE_ID");Word(b,1);Word(b,1001+i);
        for(const auto* n:{"RA_NAME","RA_ICON","RA_MODEL","RA_TEXTURE","SOUND_WOUNDED1","SOUND_WOUNDED2","SOUND_WOUNDED3"}){Text(b,n);Word(b,2);Text(b,"101");}
        for(std::size_t n=4;n<fields.size();++n){Text(b,fields[n].first);Word(b,fields[n].second);Word(b,0);}
        for(const auto* n:{"RACE","ePT_TIANHE_FAVOR","ePT_LINSHA_FAVOR","ePT_MENGLI_FAVOR","ePT_ZIYING_FAVOR","PHYSICAL_ATK_TARGET","PHYSICAL_ATK_RANGE"}){Text(b,n);Word(b,1);Word(b,0);}}
    std::istringstream input(b);return ReadRoles(input);
}
Actor ActorFixture(){const Matrix m{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};Actor a;a.frames.push_back({-1,m});a.palettes.push_back({0,m});a.mesh.vertices.resize(3);a.influences.resize(3,{{0,0,0,0},{1,0,0,0}});a.atomic_spheres={{0,{0,0,0,1}}};for(const auto* name:{"C01","C02","C04","C05"})a.clips.push_back({name,1,{}});return a;}
struct Reset final:IControllerResetServices {std::uint32_t PetIdentity() const override{return 123;} bool PetEnabled(std::uint32_t pet) const override{if(pet!=123)throw std::logic_error("foreign pet");return false;} void SetDefaultCursor() override{} void ClearPlatformInput() override{} void HideInteractionUi() override{}
    void SetMonsterPursuitStopped(bool) override{} void UpdateFlashEffect(std::uint32_t,std::uint32_t) override{} bool FlashEffectActive() const override{return false;} void StopFlashEffect() override{}};
struct Math final:IChapterControllerMotionMath {void NormalizeRwVector(Point3& v) override{const auto length=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);Check(length>0);for(auto& x:v)x/=length;}};
}
int main(){try{
    ChapterHost host;const auto roles=Roles();std::vector<UpgradeRecord> growth;
    for(unsigned i=0;i<4;++i){UpgradeRecord r;r.id=i+1;r.role_id=1001+i;r.level=1;r.experience=10;growth.push_back(r);}
    host.players.Prepare(roles,growth,[](auto){return ActorFixture();});host.players.EnterScene("Q01","Q01");
    host.controller.Initialize(800,600,ActorFixture);host.controller.SelectActor(0,1);
    host.ready_input=std::make_unique<Reset>();host.controller.ResetAndSync(true,*host.ready_input);
    host.arena=std::make_unique<ArenaResources>();host.arena->monsters_verified_empty=true;
    host.player_actions=std::make_unique<PlayerActions>(host.players,[](auto)->std::optional<std::vector<std::uint8_t>>{return {};});
    CollisionTriangle floor{};floor.points={Point3{0,0,100},Point3{-100,0,-100},Point3{100,0,-100}};
    host.arena->collision.floor={floor};
    unsigned moved{};host.player_walks=std::make_unique<PlayerWalks>(host.players,*host.player_actions,host.arena->collision,host.arena->world,[&](auto,auto,auto){++moved;});
    Math math;ChapterControllerMotion motion(host,math);motion.BeginClimb({10,0,0},{10,10,0},90,1);
    Check(host.controller.OriginalState().words[183]==0x294 && !host.scene_ui.hud_visible && host.arena->monster_pursuit_stopped);
    Check(motion.Advance(0) && host.player_walks->ControllerPathActive(0));
    for(unsigned i=0;i<200 && host.player_walks->ControllerPathActive(0);++i)(void)host.player_walks->Advance(.05f);
    Check(moved && !host.player_walks->ControllerPathActive(0));Check(motion.Advance(0));
    Check(host.players.Slots()[0].rotation[1]==90 && host.players.Slots()[0].animation=="C04");
    for(unsigned i=0;i<10 && host.controller.OriginalState().words[183];++i)(void)motion.Advance(.1f);
    Check(host.controller.OriginalState().words[183]==0 && !host.arena->monster_pursuit_stopped && host.scene_ui.hud_visible);
    Check(host.players.Slots()[0].position==Point3{10,10,0});
    std::cout<<"chapter controller climb motion checks passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
