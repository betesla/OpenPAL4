#include "ending_level_up.h"
#include "combat_ending_window_port.h"
#include "core/combat/combat_ending_window_level_up.h"
#include "core/base/preview_text_codec.h"
#include "core/combat/report.h"
#include "core/combat/system_owner.h"
#include "core/combat/combat_player_model.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_task_queue.h"
#include "core/resources/original_database.h"
#include "media/audio/sound.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
std::string FormatNotice(std::string_view format,std::string_view name,std::int32_t level,bool with_level){
    unsigned arg{};for(std::size_t i=0;i<format.size();++i){if(format[i]!='%')continue;if(++i<format.size() && format[i]=='%')continue;
        while(i<format.size() && std::string_view("-+ #0.0123456789").find(format[i])!=std::string_view::npos)++i;
        if(i==format.size() || arg>=(with_level?2u:1u) || (arg==0u?format[i]!='s':std::string_view("diuoxX").find(format[i])==std::string_view::npos))throw std::invalid_argument("Ending level notice format");
        ++arg;}
    const std::string f(format),n(name);const auto size=with_level?std::snprintf(nullptr,0u,f.c_str(),n.c_str(),level):std::snprintf(nullptr,0u,f.c_str(),n.c_str());
    if(size<0)throw std::runtime_error("Ending level notice formatting");
    std::vector<char> out(static_cast<std::size_t>(size)+1u);
    const auto written=with_level?std::snprintf(out.data(),out.size(),f.c_str(),n.c_str(),level):std::snprintf(out.data(),out.size(),f.c_str(),n.c_str());
    if(written!=size)throw std::runtime_error("Ending level notice size changed");
    return {out.data(),static_cast<std::size_t>(size)};
}
}
struct ChapterCombatEndingLevelUp::Impl final:pal4::ICombatEndingWindowLevelUpRuntime {
    static constexpr std::uint32_t name_token=0x6f000000u;
    ICombatEndingWindowPort& window;ChapterCombatEndingLevelUpHints hints;pal4::portable::CombatStartOwner& start;
    pal4::portable::ChapterCombatSystemOwner& system;pal4::portable::CombatTaskQueue& battle;
    pal4::portable::SoundServices& sound;const pal4::portable::OriginalDatabaseCatalogs& db;ChapterCombatEndingLevelUpActions actions;
    std::uint32_t row{},actor{},hint{},record{},slot{},pending{},effect{};bool busy{};
    Impl(ICombatEndingWindowPort& w,ChapterCombatEndingLevelUpHints h,pal4::portable::CombatStartOwner& s,
        pal4::portable::ChapterCombatSystemOwner& sys,pal4::portable::CombatTaskQueue& q,pal4::portable::SoundServices& audio,
        const pal4::portable::OriginalDatabaseCatalogs& data,ChapterCombatEndingLevelUpActions callbacks)
        :window(w),hints(std::move(h)),start(s),system(sys),battle(q),sound(audio),db(data),actions(std::move(callbacks)){
        if(!hints.setFlag || !hints.show || !actions.cleanup_console || !actions.create_action || !actions.cancel_action || !actions.spawn_effect || !actions.reset_effect)
            throw std::invalid_argument("Ending level-up requires actual console, actor action and effect owners");
    }
    std::uint32_t ReadWord(std::uint32_t a)override{
        if(a==row+72u || a==row+4u)return window.PresentationWord(a-window.Address());
        if(a==actor+1116u)return name_token;
        throw std::out_of_range("Ending level-up read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{if(a!=row+72u)throw std::invalid_argument("Ending level-up row");window.WritePresentationWord(a-window.Address(),v);}
    std::string ReadText(std::uint32_t a)override{if(a!=name_token)throw std::invalid_argument("Ending level-up name");return start.Registry().Player(actor).RoleData().texts[0];}
    std::string GameString(std::uint32_t id)override{return db.game_strings.at(id);}
    std::string FormatLevelNotice(std::string_view f,std::string_view n,std::int32_t v)override{return FormatNotice(f,n,v,true);}
    std::string FormatActorNotice(std::string_view f,std::string_view n)override{return FormatNotice(f,n,0,false);}
    void VisitLearnedNames(std::uint32_t list,std::uint32_t a,std::int32_t level,const LearnedNameVisitor& visit)override{
        if(list!=record || a!=actor)throw std::invalid_argument("Ending learned record");
        const auto& table=db.combat_tables.at("Stunt");
        constexpr std::array fields{"ePT_TIANHE_LV_LMT","ePT_LINSHA_LV_LMT","ePT_MENGLI_LV_LMT","ePT_ZIYING_LV_LMT"};
        const auto column=[&](std::string_view n,std::uint32_t type){const auto it=std::find_if(table.fields.begin(),table.fields.end(),[&](const auto& f){return f.name==n && f.type==type;});if(it==table.fields.end())throw std::logic_error("Ending Stunt schema");return static_cast<std::size_t>(it-table.fields.begin());};
        const auto id_col=column("ID",1u),level_col=column(fields[slot],1u),name_col=column("NAME",2u);
        for(const auto id:window.PresentationReport().learned[slot]){const auto it=std::find_if(table.rows.begin(),table.rows.end(),[&](const auto& values){return std::get<std::uint32_t>(values.at(id_col))==id;});
            if(it==table.rows.end())throw std::logic_error("Ending learned Stunt missing");
            if(std::bit_cast<std::int32_t>(std::get<std::uint32_t>(it->at(level_col)))==level)visit(std::get<std::string>(it->at(name_col)));}
    }
    void SetWindowText(std::uint32_t w,std::string_view text)override{if(w!=ReadWord(row+4u))throw std::invalid_argument("Ending level text control");window.SetControlText(w,text);}
    void SetHintFlag(std::uint32_t h,std::uint32_t flag)override{if(h!=hint || flag)throw std::invalid_argument("Ending level hint flag");hints.setFlag(h,0u);}
    void ShowHint(std::uint32_t h,std::string_view text,std::uint32_t position,float duration,std::uint32_t parent,std::uint32_t flag)override{
        if(h!=hint || position!=row+64u || parent || flag)throw std::invalid_argument("Ending level hint point");
        const auto x=std::bit_cast<float>(window.PresentationWord(position-window.Address()));const auto y=std::bit_cast<float>(window.PresentationWord(position-window.Address()+4u));
        hints.show(h,text,x,y,duration);
    }
    std::uint32_t CombatLevelUp(std::uint32_t a)override{if(a!=actor || pending)throw std::invalid_argument("Ending level action actor");pending=actions.create_action(a);return pending;}
    void RegisterActorEvent(std::uint32_t task)override{if(!task && !pending)return;if(!pending || task!=pending)throw std::invalid_argument("Ending level action identity");if(!battle.Register(task)){pending=0u;throw std::bad_alloc();}pending=0u;}
    void PlaySound(std::string_view name,std::uint32_t mode)override{if(mode!=1u || !name.ends_with(".wav"))throw std::invalid_argument("Ending level sound");if(!system.ReadByte(system.Token()+516u))(void)sound.PlayEffectSample("gamedata\\PALSound\\"+std::string(name),true);}
    std::uint32_t SpawnEffect(std::uint32_t a,std::string_view name,std::uint32_t context)override{if(a!=actor || name!="EFF17" || context!=0x8fa274u || effect)throw std::invalid_argument("Ending level effect");effect=actions.spawn_effect(a,name,"hook_ef_pos");if(!effect)throw std::logic_error("Ending level effect handle unavailable");return effect;}
    void ResetEffectHandle(std::uint32_t value)override{if(!effect || value!=effect)throw std::invalid_argument("Ending level effect handle");actions.reset_effect(effect);effect=0u;}
};
ChapterCombatEndingLevelUp::ChapterCombatEndingLevelUp(ICombatEndingWindowPort& w,ChapterCombatEndingLevelUpHints h,pal4::portable::CombatStartOwner& s,pal4::portable::ChapterCombatSystemOwner& sys,pal4::portable::CombatTaskQueue& q,pal4::portable::SoundServices& audio,const pal4::portable::OriginalDatabaseCatalogs& db,ChapterCombatEndingLevelUpActions actions)
    :impl_(std::make_unique<Impl>(w,std::move(h),s,sys,q,audio,db,std::move(actions))){}
ChapterCombatEndingLevelUp::~ChapterCombatEndingLevelUp(){if(impl_->busy || impl_->pending || impl_->effect)std::terminate();}
void ChapterCombatEndingLevelUp::CleanupCombatConsole(){if(impl_->busy)throw std::logic_error("Ending level-up active");impl_->actions.cleanup_console();}
void ChapterCombatEndingLevelUp::HandleLevelUp(std::uint32_t row,std::int32_t level,std::uint32_t actor,std::uint32_t hint,std::uint32_t record){
    auto& p=*impl_;if(p.busy)throw std::logic_error("Ending level-up reentered");const auto base=p.window.Address();
    if(row<base+116u || row>base+344u || (row-base-116u)%76u || level<1 || level>99)throw std::invalid_argument("Ending level-up row");
    const auto index=(row-base-116u)/76u;if(hint!=p.window.PresentationWord(684u+4u*index))throw std::invalid_argument("Ending level-up hint");
    unsigned dense{};bool found{};for(const auto& candidate:p.start.Roster().Players())if(candidate.source_index<4u && candidate.model->RoleData().words[4]<4u){if(candidate.actor==actor){found=true;if(dense!=index)throw std::invalid_argument("Ending level-up actor row");}++dense;}
    if(!found)throw std::invalid_argument("Ending level-up Player");
    const auto slot=p.start.Registry().Player(actor).RoleData().words[4];
    if(slot>=4u || record!=base+472u+40u*slot)throw std::invalid_argument("Ending level-up report");
    p.row=row;p.actor=actor;p.hint=hint;p.record=record;p.slot=slot;p.busy=true;
    struct Guard{Impl& owner;~Guard(){owner.busy=false;owner.row=owner.actor=owner.hint=owner.record=0u;}} guard{p};
    try{pal4::CombatEndingWindowLevelUp::Apply(row,level,actor,hint,record,p);}
    catch(...){if(p.pending && !p.battle.Contains(p.pending))p.actions.cancel_action(p.pending);if(p.effect)p.actions.reset_effect(p.effect);p.pending=p.effect=0u;throw;}
}
