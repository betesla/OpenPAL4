#include "ending_presentation.h"
#include "combat_ending_window_port.h"
#include "core/combat/combat_ending_score_updater.h"
#include "core/combat/combat_ending_prize_text_updater.h"
#include "core/combat/combat_system_ui.h"
#include "ui/game/native_scalar_text_format.h"
#include "core/combat/system_owner.h"
#include "core/combat/report.h"
#include "core/combat/combat_start_owner.h"
#include "core/combat/combat_player_model.h"
#include "core/resources/original_database.h"
#include "core/characters/player_equipment.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
std::string FormatEntry(std::string_view format,std::string_view name,std::uint32_t count){
    unsigned argument{};for(std::size_t i=0;i<format.size();++i){if(format[i]!='%')continue;if(++i<format.size() && format[i]=='%')continue;
        while(i<format.size() && std::string_view("-+ #0.0123456789").find(format[i])!=std::string_view::npos)++i;
        if(i==format.size() || argument>=2u || (argument==0u?format[i]!='s':std::string_view("diuoxX").find(format[i])==std::string_view::npos))throw std::invalid_argument("Ending reward text format");
        ++argument;}
    const std::string f(format),n(name);const auto value=std::bit_cast<std::int32_t>(count);
    const auto size=std::snprintf(nullptr,0u,f.c_str(),n.c_str(),value);if(size<0)throw std::runtime_error("Ending reward formatting");
    std::vector<char> buffer(static_cast<std::size_t>(size)+1u);
    if(std::snprintf(buffer.data(),buffer.size(),f.c_str(),n.c_str(),value)!=size)throw std::runtime_error("Ending reward formatting changed");
    return {buffer.data(),static_cast<std::size_t>(size)};
}
}
struct ChapterCombatEndingPresentation::Impl final:pal4::ICombatEndingScoreRuntime,pal4::ICombatEndingResultTextRuntime {
    static constexpr std::uint32_t source=0x69000000u,head=0x6a000000u,node=0x6b000000u,iterator=0x6c000000u;
    pal4::ICombatSystemUiRuntime& ui;pal4::portable::ChapterCombatSystemOwner& system;pal4::portable::CombatStartOwner& start;
    const pal4::portable::OriginalDatabaseCatalogs& db;const pal4::portable::EquipmentCatalog& equipment;
    std::function<void()> tasks;ICombatEndingWindowPort* window{};const pal4::portable::ChapterCombatReport* borrowed{};
    struct Node {unsigned tree;std::int32_t key;};std::map<std::uint32_t,Node> nodes;std::uint32_t next_node{};std::size_t cursor{};bool iterating{},busy{};
    Impl(pal4::ICombatSystemUiRuntime& u,pal4::portable::ChapterCombatSystemOwner& s,pal4::portable::CombatStartOwner& b,
         const pal4::portable::OriginalDatabaseCatalogs& d,const pal4::portable::EquipmentCatalog& e,std::function<void()> t)
        :ui(u),system(s),start(b),db(d),equipment(e),tasks(std::move(t)){if(!tasks)throw std::invalid_argument("Ending needs real task sequence");}
    ICombatEndingWindowPort& Window(){if(!window)throw std::logic_error("Ending presentation window not bound");return *window;}
    pal4::portable::ChapterCombatReport& Report(){return Window().PresentationReport();}
    std::uint32_t NodeFor(unsigned tree,std::int32_t key){for(const auto& [id,n]:nodes)if(n.tree==tree && n.key==key)return id;const auto id=node+(++next_node)*32u;nodes.emplace(id,Node{tree,key});return id;}
    std::uint32_t TreeHead(unsigned tree)const{return head+tree*0x100u;}
    std::uint32_t ReadWord(std::uint32_t a)override{
        auto& w=Window();const auto base=w.Address();
        if(a>=source && a<source+212u && !(a%4u)){if(!borrowed)throw std::logic_error("Ending source not borrowed");return borrowed->Word(a-source);}
        if(a==base+444u)return TreeHead(0u);
        if(a==base+460u)return TreeHead(1u);
        if(a==base+452u)return static_cast<std::uint32_t>(Report().items[0].size());
        if(a==base+468u)return static_cast<std::uint32_t>(Report().items[1].size());
        if(a>=base && a<base+720u && !(a%4u))return w.PresentationWord(a-base);
        for(unsigned t=0;t<2u;++t)if(a==TreeHead(t)){const auto& tree=Report().items[t];return tree.empty()?a:NodeFor(t,tree.begin()->first);}
        if(a>=node && ((a-node)%32u==12u || (a-node)%32u==16u)){const auto id=a-(a-node)%32u;const auto& n=nodes.at(id);return a-id==12u?std::bit_cast<std::uint32_t>(n.key):Report().items[n.tree].at(n.key);}
        if(a>=1192u && start.Registry().Contains(a-1192u))return start.Registry().Player(a-1192u).RoleData().words[4];
        throw std::out_of_range("Ending presentation read");
    }
    void WriteWord(std::uint32_t a,std::uint32_t v)override{auto& w=Window();if(a<w.Address() || a>=w.Address()+720u)throw std::out_of_range("Ending presentation write");const auto offset=a-w.Address();w.WritePresentationWord(offset,v);if(offset>=420u && offset<632u)Report().words[(offset-420u)/4u]=v;}
    void CopyTreeData(std::uint32_t d,std::uint32_t s)override{if(!borrowed)throw std::logic_error("Ending report absent");for(unsigned i=0;i<2u;++i)if(d==Window().Address()+440u+i*16u && s==source+20u+i*16u){Report().items[i]=borrowed->items[i];WriteWord(d+4u,TreeHead(i));WriteWord(d+12u,static_cast<std::uint32_t>(Report().items[i].size()));return;}throw std::invalid_argument("Ending tree copy");}
    void CopyPlayerData(std::uint32_t d,std::uint32_t s)override{if(!borrowed)throw std::logic_error("Ending report absent");for(unsigned i=0;i<4u;++i)if(d==Window().Address()+472u+i*40u && s==source+52u+i*40u){for(unsigned j=0;j<10u;++j)WriteWord(d+j*4u,borrowed->words[13u+i*10u+j]);Report().learned[i]=borrowed->learned[i];return;}throw std::invalid_argument("Ending Player copy");}
    std::uint32_t IconImage(std::uint32_t slot)override{return Window().ResolveIcon(slot);}
    std::string GameString(std::uint32_t id)override{return db.game_strings.at(id);}
    std::string ToUtf8(std::string_view s)override{return std::string(s);}
    std::string FormatMoney(std::string_view f,std::int32_t v)override{return pal4::detail::FormatScalarText(f,v,true);}
    std::string FormatEntry(std::string_view f,std::string_view n,std::uint32_t v)override{return ::FormatEntry(f,n,v);}
    void SetImage(std::uint32_t w,std::uint32_t image)override{Window().SetControlImage(w,image);}
    bool SetActorCaption(std::uint32_t w,std::uint32_t actor)override{
        return Window().SetActorCaption(w,start.Registry().Player(actor).RoleData().texts[0]);
    }
    bool SetScoreRank(std::uint32_t w,std::uint32_t rank)override{return Window().SetScoreRank(w,rank);}
    void SetText(std::uint32_t w,std::string_view text)override{Window().SetControlText(w,text);}
    void SetVisible(std::uint32_t w,bool v)override{Window().SetControlVisible(w,v);}
    float GetHeight(std::uint32_t w)override{return Window().ControlHeight(w);}
    float GetHeight(std::uint32_t w,std::uint32_t metric)override{return Window().ControlHeight(w,metric);}
    void SetYPosition(std::uint32_t w,float y)override{Window().SetControlY(w,y);}
    void SetWidth(std::uint32_t w,float value)override{Window().SetControlWidth(w,value);}
    void SetHeight(std::uint32_t w,std::uint32_t metric,float value)override{Window().SetControlHeight(w,metric,value);}
    void SetFormatting(std::uint32_t w,std::uint32_t h,std::uint32_t v)override{Window().SetControlFormatting(w,h,v);}
    float GetTextHeight(std::uint32_t w)override{return Window().ControlTextHeight(w);}
    std::uint32_t BeginActors()override{if(iterating)throw std::logic_error("Ending iterator reentered");iterating=true;cursor=0;return iterator;}
    bool ActorsDone(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Ending iterator");return cursor>=start.Roster().Players().size();}
    std::uint32_t CurrentActor(std::uint32_t i)override{if(ActorsDone(i))throw std::out_of_range("Ending iterator end");return start.Roster().Players()[cursor].actor;}
    void AdvanceActor(std::uint32_t i)override{if(ActorsDone(i))throw std::out_of_range("Ending iterator end");++cursor;}
    void ReleaseActors(std::uint32_t i)override{if(i!=iterator || !iterating)throw std::invalid_argument("Ending iterator release");iterating=false;cursor=0;}
    std::int32_t ActorBaseStat(std::uint32_t a,std::uint32_t i)override{return start.Registry().Player(a).Stat(i);}
    std::int32_t ActorCurrentStat(std::uint32_t a,std::uint32_t i)override{return start.Registry().Player(a).CurrentStat(i);}
    std::uint32_t NextTreeNode(std::uint32_t id)override{const auto& n=nodes.at(id);const auto& tree=Report().items[n.tree];const auto next=tree.upper_bound(n.key);return next==tree.end()?TreeHead(n.tree):NodeFor(n.tree,next->first);}
    std::optional<std::string> PrimaryName(std::uint32_t id)override{const auto it=db.properties.find(id);return it==db.properties.end()?std::nullopt:std::optional{it->second.name};}
    std::optional<std::string> SecondaryName(std::uint32_t id)override{const auto it=equipment.definitions.find(id);if(it==equipment.definitions.end())return std::nullopt;for(const auto& f:it->second.fields)if(f.name=="EA_NAME")return std::get<std::string>(f.value);throw std::logic_error("Ending equipment name missing");}
    void UpdateScoreTextPart2(std::uint32_t d)override{(void)pal4::CombatEndingPropertyTextUpdater::Update(d,*this);}
    void UpdateScoreText(std::uint32_t d)override{(void)pal4::CombatEndingPrizeTextUpdater::Update(d,*this);}
    void ShowEndTaskScore(std::uint32_t d)override{if(d!=Window().Address())throw std::invalid_argument("Ending sequence window");tasks();}
    int CleanupTextBuffer()override{return 0;}int CleanupFormatBuffer()override{return 0;}
};
ChapterCombatEndingPresentation::ChapterCombatEndingPresentation(pal4::ICombatSystemUiRuntime& u,pal4::portable::ChapterCombatSystemOwner& s,pal4::portable::CombatStartOwner& b,const pal4::portable::OriginalDatabaseCatalogs& d,const pal4::portable::EquipmentCatalog& e,std::function<void()> tasks):impl_(std::make_unique<Impl>(u,s,b,d,e,std::move(tasks))){}
ChapterCombatEndingPresentation::~ChapterCombatEndingPresentation()=default;
void ChapterCombatEndingPresentation::BindWindow(ICombatEndingWindowPort& w){if(impl_->window || !w.UsesUi(impl_->ui))throw std::logic_error("Ending presentation binding");impl_->window=&w;}
void ChapterCombatEndingPresentation::UnbindWindow(){if(impl_->busy)throw std::logic_error("Ending presentation active");impl_->window=nullptr;}
void ChapterCombatEndingPresentation::Show(const pal4::portable::ChapterCombatReport& report){auto& p=*impl_;if(p.busy || !p.window)throw std::logic_error("Ending presentation unavailable");p.busy=true;p.borrowed=&report;struct Guard{Impl& p;~Guard(){p.borrowed=nullptr;p.busy=false;}} guard{p};(void)pal4::CombatSystemUi::ShowEnding(p.system.Token(),Impl::source,p.ui);}
void ChapterCombatEndingPresentation::ProcessPrize(std::uint32_t token){auto& p=*impl_;if(!p.busy || !p.borrowed || token!=Impl::source)throw std::invalid_argument("Ending prize borrow");p.nodes.clear();p.next_node=0;(void)pal4::CombatEndingScoreUpdater::Update(p.Window().Address(),token,p);}
