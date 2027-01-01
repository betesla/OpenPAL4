#include "role_ui.h"
#include "core/session/interaction.h"
#ifndef PAL4_ROLE_VIEW_ONLY
#include "chapter_ui_session.h"
#endif
#include "source_control_text.h"
#include "core/session/game_session.h"
#include "ui/game/dialog.h"
#include "ui/game/tutorial_assets.h"
#include "ui/game/role_state_window_initializer.h"
#include "ui/game/role_state_window_player_info.h"
#include "ui/game/role_state_window_interaction.h"
#include "ui/game/role_state_window_events.h"
#include "ui/game/role_state_window_members.h"
#include "ui/game/role_state_window_constructor.h"
#include "ui/game/role_state_window_button_up.h"
#include "core/characters/player_manager_leader_transition.h"
#include "core/session/game_data_role_database.h"
#ifndef PAL4_ROLE_VIEW_ONLY
#include "CEGUI.h"
#include "elements/CEGUIStaticImage.h"
#include "elements/CEGUIStaticText.h"
#endif
#include "tinyxml.h"
#include <algorithm>
#include <bit>
#include <map>
#include <set>
#include <stdexcept>

namespace {
#ifndef PAL4_ROLE_VIEW_ONLY
CEGUI::String Text(std::string_view text){return CEGUI::String(reinterpret_cast<const CEGUI::utf8*>(std::string(text).c_str()));}
std::string Utf8(const CEGUI::String& s){return reinterpret_cast<const char*>(s.c_str());}
#endif
}
struct ChapterRoleUi::Impl final:pal4::IRoleStateWindowInitRuntime,pal4::IRoleStateWindowPlayerRuntime,
    pal4::IPlayerManagerPriorityRuntime,pal4::IRoleStateWindowEventRuntime,
    pal4::IRoleStateWindowConstructorRuntime,pal4::IRoleStateWindowSwapRuntime {
    static constexpr unsigned owner_token=0x1000,manager=0x2000,event_token=0x3000,player_base=0x10000;
    pal4::portable::ChapterHost& host;
#ifndef PAL4_ROLE_VIEW_ONLY
    std::unique_ptr<ChapterUiSession> ui;
#endif
    std::shared_ptr<pal4::portable::ControlPageView> view;
    std::unique_ptr<pal4::portable::DialogAssets> assets;
    struct Control {std::string name,type,text;std::array<float,2> size{};float relative_width{};unsigned role{};bool visible{};std::string font;std::array<unsigned,2> format{};};
    std::map<unsigned,Control> controls;
    std::map<std::string,unsigned> identities;
    std::map<std::string,std::string> source_types;
    std::map<std::string,std::string> source_text;
    std::map<std::pair<std::string,std::string>,unsigned> image_ids;
    std::map<unsigned,pal4::portable::UiImage> source_images;
    std::map<unsigned,unsigned> move_bindings,leave_bindings;
    std::set<unsigned> up_bindings;std::map<unsigned,unsigned> callback_words;
    ChapterRoleServices services;std::optional<unsigned> scene_type;unsigned dispatch_depth{},root_window{};
    unsigned hovered{},event_window{};float pointer_x{},pointer_y{};
    std::array<pal4::RoleStateWindowState,4> cards;
#ifndef PAL4_ROLE_VIEW_ONLY
    std::map<unsigned,CEGUI::Window*> windows;
    std::map<CEGUI::Window*,unsigned> window_ids;
    std::map<unsigned,const CEGUI::Image*> images;
#endif
    std::map<unsigned,std::string> texts;
    std::vector<pal4::GameDataUpgradeRecordView> upgrades;
    unsigned next{0x100000};bool visible{},name_live{},text_live{};
#ifndef PAL4_ROLE_VIEW_ONLY
    const CEGUI::MouseEventArgs* pointer_event{};
#endif
    pal4::RoleStateWindowState frame_state;unsigned key_code{};bool toolbar_requested{};
#ifndef PAL4_ROLE_VIEW_ONLY
    Impl(pal4::portable::ChapterHost& h,ChapterUiSession& parent,ChapterRoleServices s):host(h),ui(std::make_unique<ChapterUiSession>(parent,"system-role/")),services(std::move(s)){
        try{
            const char* sets[]{"imagesets/kuang_0.imageset","imagesets/zi_0.imageset","imagesets/gy_0.imageset","imagesets/OiramLook.imageset"};
            const char* fonts[]{"fonts/level_font.font"};
            ui->openPage(sets,"layouts/roleStateWindow.xml","fonts/system.font",fonts);
            Initialize();
        }catch(...){ui->closePage();throw;}
    }
#endif
    Impl(pal4::portable::ChapterHost& h,std::shared_ptr<pal4::portable::ControlPageView> v,ChapterRoleServices s):host(h),view(std::move(v)),services(std::move(s)){
        if(!view)throw std::invalid_argument("missing role view");
        assets=std::make_unique<pal4::portable::DialogAssets>([&h](auto name){return ReadUiMember(h,name);});
        for(const auto& c:assets->ControlTree("roleStateWindow"))source_types.emplace(c.name,c.type);
        const auto bytes=assets->Read("layouts/roleStateWindow.xml");TiXmlDocument xml;xml.Parse(std::string(bytes.begin(),bytes.end()).c_str());
        if(xml.Error()||!xml.RootElement())throw std::runtime_error("role source XML");
        const auto visit=[this](auto&& self,const TiXmlElement* node)->void{for(;node;node=node->NextSiblingElement("Window")){
            const auto* name=node->Attribute("Name");if(!name)throw std::runtime_error("role source name");
            auto& text=source_text[name];for(auto* p=node->FirstChildElement("Property");p;p=p->NextSiblingElement("Property"))
                if(p->Attribute("Name")&&std::string_view(p->Attribute("Name"))=="Text"&&p->Attribute("Value"))text=p->Attribute("Value");
            text=ChapterSourceStoredText(source_types.at(name),std::move(text));
            self(self,node->FirstChildElement("Window"));
        }};visit(visit,xml.RootElement()->FirstChildElement("Window"));
        try{Initialize();view->BindInput([this](const auto& e){if(e.kind==pal4::portable::ControlPointerEvent::Kind::move)Move(e);
            else if(e.kind==pal4::portable::ControlPointerEvent::Kind::activate)if(auto it=identities.find(e.control);it!=identities.end()&&up_bindings.contains(it->second))HandleMouseEvent(it->second);});}
        catch(...){view->SetPresented(false);throw;}
    }
    void Initialize(){
            (void)pal4::RoleStateWindowConstructor::Construct(frame_state,owner_token,1,*this,*this);LoadCards();
            // Preserve table order and original previous-level threshold lookup.
            for(unsigned i=0;i<host.upgrades.size();++i){const auto& u=host.upgrades[i];
                upgrades.push_back({i+1,u.role_id,std::bit_cast<int>(u.level),std::bit_cast<int>(u.experience)});}
            if(view)view->SetPresented(false);
#ifndef PAL4_ROLE_VIEW_ONLY
            else ui->setVisible(false);
#endif
    }
    ~Impl(){try{if(view){view->BindInput({});view->SetPresented(false);}
#ifndef PAL4_ROLE_VIEW_ONLY
        else ui->closePage();
#endif
        }catch(...) {}}
#ifndef PAL4_ROLE_VIEW_ONLY
    unsigned Bind(CEGUI::Window& w){
        if(auto it=window_ids.find(&w);it!=window_ids.end())return it->second;
        const auto id=next;next+=4;windows.emplace(id,&w);window_ids.emplace(&w,id);return id;
    }
    CEGUI::Window& Window(unsigned w)const{return *windows.at(w);}
#endif
    void StoreCards(){for(unsigned i=0;i<cards.size();++i)pal4::RoleStateWindowMembers::Store(frame_state,i,cards[i]);}
    void LoadCards(){for(unsigned i=0;i<cards.size();++i)cards[i]=pal4::RoleStateWindowMembers::Load(frame_state,i);}
    template<class F> auto Change(F&& action){const bool outer=dispatch_depth==0;if(outer)StoreCards();++dispatch_depth;
        try{const auto result=action();--dispatch_depth;if(outer){LoadCards();if(view&&visible)view->Update(0);}return result;}
        catch(...){--dispatch_depth;if(outer)LoadCards();throw;}}
    void LoadLayout(pal4::RoleStateWindowState& state,unsigned name)override{if(&state!=&frame_state||name!=1)throw std::invalid_argument("role frame layout");root_window=FindWindow("roleStateWindow/Root");state.Write(36,root_window);}
    unsigned Allocate(unsigned bytes)override{if(bytes!=24)throw std::invalid_argument("role callback size");const auto id=next;next+=0x100;return id;}
    void WriteWord(unsigned a,unsigned v)override{callback_words[a]=v;}
    unsigned Subscribe(unsigned w,pal4::RoleMouseEvent e,unsigned callback)override{
        if(callback_words.at(callback+16)!=owner_token)throw std::invalid_argument("role frame callback owner");
        const auto handler=callback_words.at(callback+8);
        if(e==pal4::RoleMouseEvent::ButtonUp&&handler==pal4::RoleStateWindowConstructor::kButtonUpHandler){
            up_bindings.insert(w);
#ifndef PAL4_ROLE_VIEW_ONLY
            if(ui)Window(w).subscribeEvent(CEGUI::Window::EventMouseButtonUp,CEGUI::Event::Subscriber([this,w](const CEGUI::EventArgs&){HandleMouseEvent(w);return true;}));
#endif
        }else if(w==root_window&&e==pal4::RoleMouseEvent::Move&&handler==pal4::RoleStateWindowConstructor::kButtonMoveHandler){
            if(view)view->SetInputBlocker("Root",true);
#ifndef PAL4_ROLE_VIEW_ONLY
            else Window(w).subscribeEvent(CEGUI::Window::EventMouseMove,CEGUI::Event::Subscriber([this](const CEGUI::EventArgs&){return Change([&]{return pal4::RoleStateWindowEvents::UpdateButtonImages(frame_state,static_cast<pal4::IRoleStateWindowPlayerRuntime&>(*this));});}));
#endif
        }else throw std::invalid_argument("role frame callback");
        for(unsigned i=0;i<24;i+=4)callback_words.erase(callback+i);return 0;
    }
    void ReleaseConnection(unsigned)override{throw std::logic_error("role subscriptions belong to their presentation");}
    unsigned RoleTag(unsigned w)override{
#ifndef PAL4_ROLE_VIEW_ONLY
        if(!view)return Window(w).getID();
#endif
        return controls.at(w).role;
    }
    static unsigned Player(unsigned i){if(i>=4)throw std::out_of_range("role player index");return player_base+i*0x2000;}
    static unsigned Index(unsigned p){if(p<player_base || (p-player_base)%0x2000 || (p-player_base)/0x2000>=4)throw std::invalid_argument("role player token");return (p-player_base)/0x2000;}
    const pal4::portable::PlayerSlot& Slot(unsigned p)const{if(!host.players.Prepared())throw std::logic_error("role requires prepared roster");return host.players.Slots().at(Index(p));}
    unsigned FindImage(std::string_view set,std::string_view image)override{
        if(view){const auto key=std::pair{std::string(set),std::string(image)};if(auto it=image_ids.find(key);it!=image_ids.end())return it->second;
            const auto id=next;next+=4;source_images.emplace(id,pal4::portable::ResolveTutorialImage(*assets,set,image));image_ids.emplace(key,id);return id;}
#ifndef PAL4_ROLE_VIEW_ONLY
        const auto* p=&CEGUI::ImagesetManager::getSingleton().getImageset(Text(set))->getImage(Text(image));
        for(const auto& [id,value]:images)if(value==p)return id;
        const auto id=next;next+=4;images.emplace(id,p);return id;
#else
        throw std::logic_error("role view is missing");
#endif
    }
    void InitializeNameBuffer()override{if(name_live)throw std::logic_error("nested role name buffer");name_live=true;}
    std::string FormatName(std::string_view pattern,int index)override{
        if(!name_live)throw std::logic_error("role name buffer not live");std::string name(pattern);
        const auto at=name.find("%d");if(at==name.npos)throw std::invalid_argument("role name pattern");name.replace(at,2,std::to_string(index));return name;
    }
    unsigned FindWindow(std::string_view name)override{
        constexpr std::string_view prefix="roleStateWindow/";
        if(!name.starts_with(prefix))throw std::invalid_argument("foreign role control");
        const std::string local(name.substr(prefix.size()));
        if(view){if(auto it=identities.find(local);it!=identities.end())return it->second;
            const auto r=view->Rectangle(local);const auto id=next;next+=4;
            Control c;c.name=local;c.type=source_types.at(local);c.text=source_text.at(local);c.size={r[2],r[3]};c.relative_width=view->RelativeSize(local)[0];c.visible=view->IsVisible(local,false);
            controls.emplace(id,std::move(c));identities.emplace(local,id);return id;}
#ifndef PAL4_ROLE_VIEW_ONLY
        return Bind(ui->window(local.c_str()));
#else
        throw std::logic_error("role view is missing");
#endif
    }
    void SetRoleIndex(unsigned w,unsigned i)override{if(view)controls.at(w).role=i;
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setID(i);
#endif
    }
    void SetEnabled(unsigned w,bool enabled)override{if(view)view->SetEnabled(controls.at(w).name,enabled);
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setEnabled(enabled);
#endif
    }
    void SetFont(unsigned w,std::string_view font)override{if(view){
            if(font!="Level_font")throw std::invalid_argument("role bitmap font binding");
            auto& c=controls.at(w);
            if(!c.name.starts_with("RoleLevel"))throw std::invalid_argument("role numbered level control");
            c.font=font;
        }
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setFont(Text(font));
#endif
    }
    void SetTextFormatting(unsigned w,unsigned h,unsigned v)override{
        if(view){auto& c=controls.at(w);c.format={h,v};if(c.font.empty())view->SetTextFormatting(c.name,h,v);return;}
#ifndef PAL4_ROLE_VIEW_ONLY
        auto& text=dynamic_cast<CEGUI::StaticText&>(Window(w));
        text.setHorizontalFormatting(static_cast<CEGUI::StaticText::HorzFormatting>(h));
        text.setVerticalFormatting(static_cast<CEGUI::StaticText::VertFormatting>(v));
#endif
    }
    float Width(unsigned w)const{
#ifndef PAL4_ROLE_VIEW_ONLY
        if(!view)return Window(w).getWidth();
#endif
        return controls.at(w).relative_width;
    }
    unsigned WidthBits(unsigned w)override{return std::bit_cast<unsigned>(Width(w));}
    void Subscribe(unsigned w,pal4::RoleMouseEvent event,unsigned handler,unsigned owner,bool)override{
        if(owner!=owner_token)throw std::invalid_argument("role callback owner");
        if((event==pal4::RoleMouseEvent::Move && handler!=pal4::RoleStateWindowInitializer::kMouseMoveHandler)||
           (event==pal4::RoleMouseEvent::Leave && handler!=pal4::RoleStateWindowInitializer::kMouseLeaveHandler)||
           event==pal4::RoleMouseEvent::ButtonUp)throw std::invalid_argument("role initializer callback");
        const auto card=RoleTag(w)-1;
        if(card>=cards.size())throw std::invalid_argument("role callback card identity");
        if(view){(event==pal4::RoleMouseEvent::Move?move_bindings:leave_bindings)[w]=card;view->SetInputBlocker(controls.at(w).name,true);return;}
#ifndef PAL4_ROLE_VIEW_ONLY
        const auto& key=event==pal4::RoleMouseEvent::Move?CEGUI::Window::EventMouseMove:CEGUI::Window::EventMouseLeaves;
        Window(w).subscribeEvent(key,CEGUI::Event::Subscriber([this,card,event](const CEGUI::EventArgs& e){
            if(event==pal4::RoleMouseEvent::Leave)return pal4::RoleStateWindowInteraction::OnMouseLeave(cards[card],*this);
            const auto* saved=pointer_event;pointer_event=&static_cast<const CEGUI::MouseEventArgs&>(e);
            try{const auto result=pal4::RoleStateWindowInteraction::OnMouseMove(cards[card],event_token,*this);pointer_event=saved;return result;}
            catch(...){pointer_event=saved;throw;}
        }));
#endif
    }
    unsigned CleanupNameBuffer()override{if(!name_live)throw std::logic_error("role name buffer not live");name_live=false;return 0;}
    void SetVisible(unsigned w,bool value)override{if(view){auto& c=controls.at(w);c.visible=value;view->SetVisible(c.name,value);}
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setVisible(value);
#endif
    }
    void SetImage(unsigned w,std::string_view set,std::string_view image)override{SetImage(w,FindImage(set,image));}
    void ClearImage(unsigned w)override{if(view)view->SetImage(controls.at(w).name,std::nullopt);
#ifndef PAL4_ROLE_VIEW_ONLY
        else dynamic_cast<CEGUI::StaticImage&>(Window(w)).setImage(static_cast<const CEGUI::Image*>(nullptr));
#endif
    }
    void SetImage(unsigned w,unsigned image)override{if(view)view->SetImage(controls.at(w).name,source_images.at(image));
#ifndef PAL4_ROLE_VIEW_ONLY
        else dynamic_cast<CEGUI::StaticImage&>(Window(w)).setImage(images.at(image));
#endif
    }
    unsigned PlayerManager()override{return manager;}
    unsigned PlayerByIndex(unsigned m,unsigned i)override{if(m!=manager)throw std::invalid_argument("role roster token");return i<4 && host.players.Prepared()?Player(i):0;}
    unsigned TextToken(std::string text){const auto id=next;next+=4;texts.emplace(id,std::move(text));return id;}
    unsigned ReadWord(unsigned address)override{
        if(address==0x4000+16)return key_code;
        if(address==owner_token+0x254)return frame_state.Read(596);
        if(address==0x90000+0x34&&scene_type)return *scene_type;
        if(address==event_token+8){
#ifndef PAL4_ROLE_VIEW_ONLY
            if(pointer_event)return pointer_event->window?Bind(*pointer_event->window):0;
#endif
            return event_window;
        }
        for(unsigned i=0;i<4;++i){const auto p=Player(i);if(address==p+0xb08)return Slot(p).inventory_enabled;
            if(address==p+0xa48)return i;
            if(address==p+0x9fc)return TextToken(Slot(p).role.Text("RA_NAME"));}
        throw std::out_of_range("role player field");
    }
    void PreparePlayerData(unsigned data,unsigned order)override{host.players.SetPartyOrder(Index(data-0x654),order);}
    void OnPartyLeaderChanged(unsigned player)override{
        if(!host.arena || player==host.players.Leader() || !host.players.Slots().at(player).inventory_enabled)return;
        if(!host.game_services || !host.game_services->set_leader)
            throw std::logic_error("role swap requires the scene leader service");
        pal4::interaction::ChoiceScope manual(pal4::interaction::allow(host.arena->description.world,
            &pal4::interaction::Rules::order));
        host.game_services->set_leader(static_cast<std::int32_t>(player));
    }
    void BeginTextBuffer()override{if(text_live)throw std::logic_error("nested role text buffer");text_live=true;}
    void EndTextBuffer()override{if(!text_live)throw std::logic_error("role text buffer not live");text_live=false;texts.clear();}
    std::string ConvertToUtf8(unsigned text)override{return text==pal4::RoleStateWindowPlayerInfo::kEmptyTextAddress?std::string{}:texts.at(text);}
    int ElementValue(unsigned data,unsigned element)override{return std::bit_cast<int>(Slot(data-0x654).progress.effective.elements.at(element));}
    int BaseValue(unsigned data,unsigned field)override{return std::bit_cast<int>(Slot(data-0x654).progress.effective.core.at(field));}
    int CurrentValue(unsigned data,unsigned field)override{
        const auto& p=Slot(data-0x654).progress;switch(field){case 4:return p.level;case 5:return p.experience;case 7:return p.hp;case 8:return p.rage;case 9:return p.mp;default:throw std::out_of_range("role current stat");}
    }
    unsigned TriggerText(unsigned id)override{return TextToken(host.interaction_text.at(id));}
    int NextLevelThreshold(unsigned role,int level)override{return pal4::GameDataUpgradeSelector::NextValue(upgrades,role,level);}
    void SetText(unsigned w,const std::string& text)override{if(view){auto& c=controls.at(w);c.text=ChapterSourceStoredText(c.type,text);
            // The authored Rml role caption has text even though its source
            // control is a StaticImage.
            if(ChapterSourceControlDrawsText(c.type)||c.name.starts_with("RoleName"))view->SetText(c.name,c.text);
        }
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setText(Text(text));
#endif
    }
    void SetLevel(unsigned w,std::int32_t level)override{
        if(!view){pal4::IRoleStateWindowPlayerRuntime::SetLevel(w,level);return;}
        auto& c=controls.at(w);
        c.text=pal4::RoleStateWindowLevelText::FormatText(level);
        view->SetRoleLevel(c.name,level);
    }
    void SetPortraitVariant(unsigned w,unsigned portrait)override{
        if(view)view->SetVariant(controls.at(w).name,portrait);
    }
    void SetCaptionAppearance(unsigned w,pal4::UiCaptionAppearance appearance)override{
        if(!view)return;
        const auto& name=controls.at(w).name;
        view->SetSelected(name,appearance==pal4::UiCaptionAppearance::selected);
        view->SetHighlighted(name,appearance==pal4::UiCaptionAppearance::hovered);
    }
    void SetWidth(unsigned w,float width)override{if(view){auto& c=controls.at(w);c.relative_width=width;
            // Source windows retain CEGUI's default Relative metrics mode.
            c.size[0]=width*view->ParentSize(c.name)[0];view->SetSize(c.name,c.size);
        }
#ifndef PAL4_ROLE_VIEW_ONLY
        else Window(w).setWidth(width);
#endif
    }
    int GetPriority(unsigned data)override{return std::bit_cast<int>(Slot(data-0x654).script_index);}
    // Source role-card selection does not request mouse capture.
    unsigned CapturedWindow()override{
#ifndef PAL4_ROLE_VIEW_ONLY
        if(!view){auto* w=CEGUI::Window::getCaptureWindow();return w?Bind(*w):0;}
#endif
        return 0;
    }
    unsigned RootWindow()override{
#ifndef PAL4_ROLE_VIEW_ONLY
        if(!view){auto* w=CEGUI::System::getSingleton().getGUISheet();return w?Bind(*w):0;}
#endif
        return visible?owner_token:0;
    }
    unsigned ChildAtPosition(unsigned root,unsigned point)override{
        if(view){if(root!=owner_token||point!=event_token+12)throw std::invalid_argument("role ordinary pointer");const auto name=view->HitControl(pointer_x,pointer_y);const auto it=identities.find(name);return it==identities.end()?0:it->second;}
#ifndef PAL4_ROLE_VIEW_ONLY
        if(point!=event_token+12 || !pointer_event)throw std::invalid_argument("role pointer event position");
        auto* w=Window(root).getChildAtPosition(pointer_event->position);return w?Bind(*w):0;
#else
        throw std::logic_error("role view is missing");
#endif
    }
    bool IsVisible(unsigned w,bool local_only)override{
#ifndef PAL4_ROLE_VIEW_ONLY
        if(!view)return Window(w).isVisible(local_only);
#endif
        return controls.at(w).visible&&(local_only||visible);
    }
    void Close(unsigned target)override{if(target!=owner_token)throw std::invalid_argument("role close owner");if(view){Cancel();view->SetPresented(false);}
#ifndef PAL4_ROLE_VIEW_ONLY
        else ui->setVisible(false);
#endif
        visible=false;
    }
    void Move(const pal4::portable::ControlPointerEvent& e){
        pointer_x=e.x;pointer_y=e.y;const auto it=identities.find(e.control);const auto current=it==identities.end()?0:it->second;
        if(current!=hovered){if(auto old=leave_bindings.find(hovered);old!=leave_bindings.end())(void)pal4::RoleStateWindowInteraction::OnMouseLeave(cards[old->second],*this);hovered=current;}
        if(auto binding=move_bindings.find(current);binding!=move_bindings.end()){event_window=current;(void)pal4::RoleStateWindowInteraction::OnMouseMove(cards[binding->second],event_token,*this);}
        else if(current==root_window)(void)Change([&]{return pal4::RoleStateWindowEvents::UpdateButtonImages(frame_state,static_cast<pal4::IRoleStateWindowPlayerRuntime&>(*this));});
    }
    void Cancel(){if(!view)return;view->PointerCancel();if(auto it=leave_bindings.find(hovered);it!=leave_bindings.end())(void)pal4::RoleStateWindowInteraction::OnMouseLeave(cards[it->second],*this);hovered=event_window=0;}
    unsigned FrameManager()override{return manager;}
    void ProcessEvent(unsigned tree,unsigned key,unsigned first,unsigned second)override{
        if(tree!=manager+260||key!=pal4::RoleStateWindowEvents::kCloseEvent||first!=1||second)throw std::invalid_argument("role toolbar return event");toolbar_requested=true;
    }
    unsigned ActivePlayerCount(unsigned m)override{if(m!=manager)throw std::invalid_argument("role roster count");return static_cast<unsigned>(std::count_if(host.players.Slots().begin(),host.players.Slots().end(),[](const auto& p){return p.inventory_enabled;}));}
    std::string WarningText(unsigned id)override{return host.interaction_text.at(id);}
    unsigned CreateCommonDialog()override{if(!services.warning)throw std::logic_error("role swap requires common dialog service");return 1;}
    std::uint8_t ShowDialog(unsigned dialog,const std::string& text,unsigned x,unsigned y,unsigned style,unsigned option)override{
        if(dialog!=1||x!=0x3f000000||y!=x||style!=4||option)throw std::invalid_argument("role swap warning arguments");services.warning(text);return 0;
    }
    std::uint8_t PlaySound(std::string_view file,unsigned repeats)override{
        if(!host.sound_services||!file.ends_with(".wav"))throw std::logic_error("role swap requires UI sound service");
        (void)host.sound_services->PlayUiSound(file.substr(0,file.size()-4),repeats);return 0;
    }
    void HandleMouseEvent(unsigned window)override{if(!up_bindings.contains(window))throw std::invalid_argument("role activation control");const auto saved=event_window;event_window=window;
#ifndef PAL4_ROLE_VIEW_ONLY
        const auto* saved_pointer=pointer_event;pointer_event=nullptr;
#endif
        const auto restore=[&]{
            event_window=saved;
#ifndef PAL4_ROLE_VIEW_ONLY
            pointer_event=saved_pointer;
#endif
        };
        try{(void)Change([&]{return pal4::RoleStateWindowButtonUp::Handle(frame_state,owner_token,event_token,*this,*this);});restore();}
        catch(...){restore();throw;}
    }
    bool Key(unsigned key){
        if(!visible)return false;key_code=key;
        return Change([&]{return pal4::RoleStateWindowEvents::OnEvent(frame_state,owner_token,0x4000,*this);});
    }
    void Open(){
        if(!host.players.Prepared())throw std::logic_error("role requires prepared player data");
        // The original UI takes the first Scene row matching loaded world/area.
        // Keep the row's TYPE value, not a UI-side permission approximation.
        const auto& leader=Slot(Player(host.players.Leader()));
        const auto world=host.arena?host.arena->description.world:leader.world;
        const auto area=host.arena?host.arena->description.scene:leader.scene;
        const auto upper=[](std::string s){for(auto& c:s)if(c>='a'&&c<='z')c=char(c-'a'+'A');return s;};
        scene_type.reset();for(const auto& row:host.original_scenes)if(upper(row.world)==upper(world)&&upper(row.scene)==upper(area)){scene_type=row.type;break;}
        if(scene_type && *scene_type!=2 && pal4::interaction::allow(world,&pal4::interaction::Rules::order))
            scene_type=2; // permission only, does not mutate the original Scene row
        frame_state.Write(592,scene_type?0x90000:0);frame_state.Write(596,ActivePlayerCount(manager));
        std::vector<unsigned> players;
        for(unsigned i=0;i<4;++i){pal4::RoleStateWindowInteraction::SetVisible(cards[i],false,static_cast<pal4::IRoleStateWindowPlayerRuntime&>(*this));if(Slot(Player(i)).inventory_enabled)players.push_back(Player(i));}
        std::sort(players.begin(),players.end(),[this](auto a,auto b){return pal4::PlayerManagerLeaderTransition::ComparePlayerStates(a,b,*this);});
        for(unsigned i=0;i<players.size();++i)pal4::RoleStateWindowPlayerInfo::Update(cards[i],Index(players[i]),*this);
        frame_state.Write(588,0);toolbar_requested=false;if(view){Cancel();view->SetPresented(true);view->Update(0);}
#ifndef PAL4_ROLE_VIEW_ONLY
        else ui->setVisible(true);
#endif
        visible=true;
    }
    ChapterRoleSnapshot Snapshot()const{
        ChapterRoleSnapshot s;s.visible=visible;
        for(unsigned i=0;i<4;++i){const auto& c=cards[i];auto& out=s.cards[i];out.player=c.Read(0);out.selection=c.Read(4);
            const auto displayed=[&](unsigned offset){
#ifndef PAL4_ROLE_VIEW_ONLY
                if(!view)return Window(c.Read(offset)).isVisible(false);
#endif
                return visible&&controls.at(c.Read(offset)).visible;
            };
            out.visible=displayed(12);out.curtain=displayed(76);
            const auto text=[&](unsigned offset){
#ifndef PAL4_ROLE_VIEW_ONLY
                if(!view)return Utf8(Window(c.Read(offset)).getText());
#endif
                return controls.at(c.Read(offset)).text;
            };
            out.level=text(20);out.hp=text(48);out.mp=text(52);out.rage=text(56);out.experience=text(84);out.remaining=text(92);
            for(unsigned j=0;j<5;++j)out.elements[j]=text(24+j*4);
            for(unsigned j=0;j<3;++j)out.bar_widths[j]=Width(c.Read(60+j*4));
        }return s;
    }
};
#ifndef PAL4_ROLE_VIEW_ONLY
ChapterRoleUi::ChapterRoleUi(pal4::portable::ChapterHost& h,ChapterUiSession& owner,ChapterRoleServices services):impl_(std::make_unique<Impl>(h,owner,std::move(services))){}
#endif
ChapterRoleUi::ChapterRoleUi(pal4::portable::ChapterHost& h,std::shared_ptr<pal4::portable::ControlPageView> view,ChapterRoleServices services):impl_(std::make_unique<Impl>(h,std::move(view),std::move(services))){}
ChapterRoleUi::~ChapterRoleUi()=default;
void ChapterRoleUi::Open(){impl_->Open();}
void ChapterRoleUi::Close(){impl_->Close(Impl::owner_token);}
void ChapterRoleUi::Update(float elapsed){if(impl_->view)impl_->view->Update(elapsed);}
void ChapterRoleUi::Draw(float elapsed){if(impl_->view)impl_->view->Draw(elapsed);}
void ChapterRoleUi::PointerMove(float x,float y){if(impl_->view)impl_->view->PointerMove(x,y);}
void ChapterRoleUi::PointerDown(){if(impl_->view)impl_->view->PointerDown();}
void ChapterRoleUi::PointerUp(){if(impl_->view)impl_->view->PointerUp();}
void ChapterRoleUi::PointerCancel(){impl_->Cancel();}
bool ChapterRoleUi::Key(unsigned key){return impl_->Key(key);}
bool ChapterRoleUi::TakeToolbarRequested(){const auto value=impl_->toolbar_requested;impl_->toolbar_requested=false;return value;}
ChapterRoleSnapshot ChapterRoleUi::Snapshot()const{return impl_->Snapshot();}
#ifndef PAL4_ROLE_VIEW_ONLY
CEGUI::Window& ChapterRoleUi::Root(){if(!impl_->ui)throw std::logic_error("ordinary role has no legacy root");return impl_->ui->root();}
void ChapterRoleUi::AbandonGraphics()noexcept{if(impl_->ui)impl_->ui->abandonGraphics();}
#else
void ChapterRoleUi::AbandonGraphics()noexcept{}
#endif
