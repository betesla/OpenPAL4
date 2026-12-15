#include "rmlui_scene_help.h"
#include "ui/game/help_window.h"
#include "core/session/game_session.h"
#include "core/objects/object_memory.h"
#include "core/base/preview_text_codec.h"
#include "ui/game/dialog_layout.h"
#include "ui/game/tutorial_assets.h"
#include "ui/rmlui/views/control_page_view.h"
#include <SDL.h>
#include <algorithm>
#include <bit>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class RmlSceneHelp::Impl final:public IHelpWindowRuntime {
    struct Binding {unsigned window;HelpWindowEvent event;unsigned callback;};
    std::vector<Binding> bindings_;
    struct Item {unsigned key;std::string text;bool unread{};};
    struct List {std::vector<unsigned> rows;int hover{-1};float scroll{};unsigned columns{};std::optional<unsigned> ensure;std::vector<unsigned> published;bool replaced{true};};
    struct Record {std::array<unsigned,8> words{};std::string title;};
    portable::ChapterHost& host_; SeedRandom seed_;
    unsigned manager_{0x200000u};
    std::array<unsigned,21> state_{};portable::ObjectMemory memory_;
    std::map<unsigned,std::string> windows_;std::map<std::string,unsigned> names_;
    std::map<unsigned,List> lists_;std::map<unsigned,Item> items_;std::set<unsigned> allocations_;
    std::vector<HelpTopicEntry> topics_;std::vector<Record> records_;std::map<unsigned,std::string> texts_;
    portable::UiImage unread_;unsigned next_window_{0x10000u},next_item_key_{1};bool closed_{},publishing_{};unsigned depth_{};
    std::array<unsigned,5> event_{};
    static constexpr unsigned event_address=0x300000u,global_address=0x400000u,record_address=0x500000u,text_address=0x600000u;
    unsigned Base()const{return 0x100000u;}
    const std::string& Name(unsigned w)const{return windows_.at(w);}
    static std::string Utf8(std::string_view raw){return std::string(raw);}
    unsigned Word(unsigned offset)const{return state_.at(offset/4);}
    void Sync(){if(!view->Presented())return;for(auto& [w,l]:lists_){const auto s=view->ListSnapshot(Name(w));l.scroll=s.scroll;}}
    void Publish(){
        if(publishing_)return;publishing_=true;
        try{for(auto& [w,l]:lists_){std::vector<portable::ControlListRow> rows;std::vector<unsigned> keys;for(auto id:l.rows){portable::ControlListRow r;
                    if(id){const auto& item=items_.at(id);r.key=item.key;r.text=item.text;if(item.unread)r.marker=portable::ControlRowImage{unread_,140,-2,true};}keys.push_back(r.key);rows.push_back(std::move(r));}
                view->SetListRows(Name(w),rows,!l.replaced&&keys==l.published);l.published=std::move(keys);l.replaced=false;
                view->SetListHover(Name(w),l.hover,false);view->SetListScroll(Name(w),l.scroll);
                if(l.ensure){view->ScrollListRow(Name(w),*l.ensure,false);l.ensure.reset();}l.scroll=view->ListSnapshot(Name(w)).scroll;
            }publishing_=false;
        }catch(...){publishing_=false;throw;}
    }
    template<class F> void Change(F f){if(closed_)throw std::logic_error("retired Help window");const bool outer=depth_++==0;try{if(outer)Sync();f();--depth_;if(outer&&Visible())Publish();}catch(...){if(depth_)--depth_;throw;}}
    void Key(unsigned scan){if(!Visible())return;Change([&]{event_.fill(0);event_[4]=scan;
        if(IsWindowVisible(Word(0x3c),false)){(void)HelpWindow::OnKeyDown(Base()+0x44,event_address,*this);return;}
        if(scan==1){HelpWindow::SetVisible(Base(),false,0,*this);return;}
        if(scan==28){(void)HelpWindow::OnShow(Base(),*this);return;}
        if(scan==200||scan==208)MoveHoverItem(Word(0x34),scan==200);
    });}
    void Pointer(const portable::ControlPointerEvent& e){if(closed_||publishing_||!Visible())return;Change([&]{
        const auto found=names_.find(e.control);if(found==names_.end())return;const auto w=found->second;
        const auto list=lists_.find(w);if(list!=lists_.end()&&e.row>=0&&e.row<int(list->second.rows.size()))list->second.hover=e.row;
        for(const auto& binding:bindings_){if(binding.window!=w)continue;
            const bool hover=e.kind==portable::ControlPointerEvent::Kind::move&&binding.event==HelpWindowEvent::HoverRowChanged;
            const bool activate=e.kind==portable::ControlPointerEvent::Kind::activate&&(binding.event==HelpWindowEvent::Clicked||binding.event==HelpWindowEvent::MouseClick);
            if(!hover&&!activate)continue;const auto method=memory_.ReadDword(binding.callback+8);
            if(method==0x4b7ff0u)continue;
            if(method==0x4b6890u){HelpWindow::SetVisible(Base(),false,0,*this);return;}
            if(e.row<0)return;
            if(method==0x4a7880u)(void)HelpWindow::OnListChanged(Base(),*this);
            else if(method==0x4a7820u)(void)HelpWindow::OnShow(Base(),*this);
            else throw std::logic_error("unbound Help source event method");
        }
    });}
    void ReadCatalog(){
        for(const auto& topic:host_.help_topics)topics_.push_back({topic.id,topic.title});
        records_.reserve(host_.help_tips.size());
        for(const auto& row:host_.help_tips){Record r;r.words[0]=row.id;r.words[1]=row.topic_id;r.words[2]=std::bit_cast<unsigned>(row.unlock_progress);r.title=row.title;
            r.words[7]=text_address+unsigned(records_.size())*0x100u;texts_[r.words[7]]=row.text;records_.push_back(std::move(r));}
    }
public:
    std::shared_ptr<portable::ControlPageView> view;
    Impl(portable::ChapterHost& host,Rml::Context& context,const std::string& root,portable::UiReader reader,SeedRandom seed)
        :host_(host),seed_(std::move(seed)){
        if(!seed_ || !host_.settings_store)throw std::invalid_argument("Help requires live RNG and settings owners");
        view=rmlui::CreateControlPageView(context,root,reader,"HelpWindow");
        ReadCatalog();portable::DialogAssets assets(std::move(reader));unread_=portable::ResolveTutorialImage(assets,"gy0","equiped");
        (void)HelpWindow::Construct(Base(),0,*this);
        view->SetInputBlocker("ImgDisusedMask",true);view->BindInput([this](const auto& e){Pointer(e);});view->BindKeyInput([this](unsigned scan){Key(scan);});
    }
    ~Impl(){try{Close();}catch(...) {}}
    bool Visible()const{return view&&view->Presented();}
    void Show(unsigned topic){Change([&]{event_.fill(0);event_[0]=1;event_[1]=topic;(void)HelpWindow::HandleShow(event_address,*this);});}
    void SetVisible(bool value){Change([&]{HelpWindow::SetVisible(Base(),value,0,*this);});}
    void Close(){if(closed_)return;if(depth_)throw std::logic_error("Help owner retired during action");
        if(view){view->BindInput({});view->BindKeyInput({});if(Visible())HelpWindow::SetVisible(Base(),false,0,*this);view->SetPresented(false);}closed_=true;}
    bool Owns(unsigned a)const{return a==Base()+0x28||a==Base()+0x44;}
    SceneHelpSnapshot Snapshot(){const auto selected=HelpWindow::SelectedContentData(Base(),*this);
        return {Visible(),IsWindowVisible(Word(0x3c),false),HelpWindow::SelectedTopicId(Base(),*this),
                selected?ReadWord(selected):0u,RowCount(Word(0x34)),RowCount(Word(0x38))};}
    void LoadLayout(unsigned object,unsigned)override{if(object!=Base())throw std::invalid_argument("Help layout owner");
        for(const char* name:{"Root","EditInfo","BtnClose","ImgDisusedMask","List1","List2"}){const auto id=next_window_;next_window_+=0x1000;windows_[id]=name;names_[name]=id;if(std::string_view(name).starts_with("List"))lists_[id]={};}state_[9]=names_.at("Root");}
    void WriteWord(unsigned address,unsigned value)override{
        if(address>=Base()&&address<Base()+sizeof(state_)&&(address-Base())%4==0){state_[(address-Base())/4]=value;return;}
        const auto global=GlobalData();if(address>=global+0x54&&address<global+0x74&&(address-global)%4==0){host_.settings.help_seen.at((address-global-0x54u)/4u)=value;return;}
        if(!std::any_of(allocations_.begin(),allocations_.end(),[&](auto p){return address==p||address==p+8||address==p+12||address==p+16||address==p+0x138;}))throw std::invalid_argument("Help unowned scalar write");memory_.WriteDword(address,value);
    }
    unsigned ReadWord(unsigned address)override{
        if(address==0x90dec0)return std::bit_cast<unsigned>(host_.game_globals[0]);
        if(address>=Base()&&address<Base()+sizeof(state_)&&(address-Base())%4==0)return state_[(address-Base())/4];
        const auto global=GlobalData();if(address>=global+0x54&&address<global+0x74&&(address-global)%4==0)return host_.settings.help_seen.at((address-global-0x54u)/4u);
        if(address>=record_address && address<record_address+records_.size()*0x100u){const auto index=(address-record_address)/0x100u,off=(address-record_address)%0x100u;if(off<32u && off%4u==0)return records_.at(index).words[off/4u];}
        for(const auto& [w,l]:lists_){if(address==w+0x4c0)return unsigned(l.hover);if(address==w+0x4b4)return w+0x800;}
        if(address>=event_address&&address<event_address+sizeof(event_))return event_[(address-event_address)/4];
        if(allocations_.contains(address-0x138))return memory_.ReadDword(address);
        throw std::invalid_argument("Help unowned scalar read");
    }
    unsigned DestroyBase(unsigned)override{return 0;}
    unsigned GetWindow(std::string_view name)override{if(!name.starts_with("HelpWindow/"))throw std::invalid_argument("Help source control");return names_.at(std::string(name.substr(11)));}
    unsigned Allocate(unsigned bytes)override{if(bytes!=0x214&&bytes!=0x18)throw std::invalid_argument("Help owned record size");const auto p=memory_.Allocate(bytes);allocations_.insert(p);return p;}
    unsigned Subscribe(unsigned window,HelpWindowEvent event,unsigned callback)override{(void)Name(window);if(!allocations_.contains(callback))throw std::invalid_argument("Help callback allocation");bindings_.push_back({window,event,callback});return 0;}
    void ReleaseConnection(unsigned)override{throw std::logic_error("Help value subscriptions own no DLL connection");}
    unsigned ColumnCount(unsigned w)override{return lists_.at(w).columns;}
    void RemoveColumn(unsigned w,unsigned i)override{if(i)throw std::invalid_argument("Help column");lists_.at(w).columns=0;}
    void SetSortDirection(unsigned,unsigned d)override{if(d)throw std::invalid_argument("Help sorting");}
    void SetUserColumnSizing(unsigned,bool v)override{if(v)throw std::invalid_argument("Help column resize");}
    void SetUserColumnDragging(unsigned,bool v)override{if(v)throw std::invalid_argument("Help column drag");}
    void SetUserSortControl(unsigned,bool v)override{if(v)throw std::invalid_argument("Help sort control");}
    void AddColumn(unsigned w,std::u32string_view,unsigned id,float fraction)override{if(id||fraction!=1)throw std::invalid_argument("Help full-width column");lists_.at(w).columns=1;view->SetListColumn(Name(w),"",fraction,false);}
    void WriteByte(unsigned a,std::uint8_t value)override{if(!lists_.contains(a-0x4d7)||value)throw std::invalid_argument("Help list flag");}
    void SetAlwaysOnTop(unsigned w,bool value)override{view->SetAlwaysOnTop(Name(w),value);}
    unsigned TickCount()override{return SDL_GetTicks();}
    void ClassifyTimeValue(unsigned value)override{seed_(value);}
    void SetParent(unsigned object,bool value,unsigned parent)override{if(object!=Base()||parent)throw std::invalid_argument("Help desktop parent");view->SetPresented(value);}
    unsigned FrameManager()override{return manager_;}
    void RemoveCallback(unsigned collection,unsigned callback)override{if(collection!=manager_+0x134||!Owns(callback))throw std::invalid_argument("Help activity remove");(void)callback;}
    void InsertCallback(unsigned collection,unsigned callback)override{if(collection!=manager_+0x134||!Owns(callback))throw std::invalid_argument("Help activity insert");(void)callback;}
    void SetVisible(unsigned w,bool value)override{view->SetVisible(Name(w),value);}
    void ResetList(unsigned w)override{auto& l=lists_.at(w);for(auto item:l.rows)if(item){items_.erase(item);allocations_.erase(item);(void)memory_.Free(item);}l.rows.clear();l.replaced=true;l.hover=-1;l.scroll=0;l.ensure.reset();}
    void SetText(unsigned w,std::u32string_view text)override{view->SetText(Name(w),portable::EncodeDialogUtf8(text));}
    void SetModal(unsigned w,bool)override{if(Name(w)!="Root")throw std::invalid_argument("Help modal root");}
    void HandleFrameEvent(unsigned name,const std::array<unsigned,2>& e)override{if(name!=HelpWindow::kNamePointer)throw std::invalid_argument("Help show frame");HelpWindow::SetVisible(Base(),e[0]!=0,e[1],*this);}
    unsigned FindFrame(unsigned m,unsigned name)override{if(m!=manager_||name!=HelpWindow::kNamePointer)throw std::invalid_argument("Help frame lookup");return Base();}
    std::vector<HelpTopicEntry> TopicEntries()override{return topics_;}
    std::vector<HelpContentEntry> ContentEntries()override{std::vector<HelpContentEntry> out;for(std::size_t i=0;i<records_.size();++i){const auto& r=records_[i];out.push_back({record_address+unsigned(i)*0x100u,r.words[0],r.words[1],r.title,std::bit_cast<int>(r.words[2])});}return out;}
    std::string ReadText(unsigned a)override{return std::string(texts_.at(a));}
    std::string ConvertToUtf8(std::string_view text)override{return Utf8(text);}
    void AddRow(unsigned w,unsigned index)override{if(index)throw std::invalid_argument("Help row source column");lists_.at(w).rows.push_back(0);}
    unsigned RowCount(unsigned w)override{return lists_.at(w).rows.size();}
    unsigned ConstructListItem(unsigned storage,unsigned w,std::u32string_view text,bool unread)override{(void)lists_.at(w);if(!allocations_.contains(storage))throw std::invalid_argument("Help item allocation");if(!next_item_key_)throw std::overflow_error("Help view item identity overflow");items_[storage]={next_item_key_++,portable::EncodeDialogUtf8(text),unread};return storage;}
    void FreeItem(unsigned item)override{items_.erase(item);allocations_.erase(item);(void)memory_.Free(item);}
    void SetItem(unsigned w,unsigned item,unsigned column,unsigned row)override{if(column||!items_.contains(item))throw std::invalid_argument("Help item identity");lists_.at(w).rows.at(row)=item;}
    void ScrollRowToVisible(unsigned w,unsigned row)override{lists_.at(w).ensure=row;}
    void HandleMouseEvent(unsigned w)override{(void)Name(w);view->PointerCancel();}
    void MoveHoverItem(unsigned w,bool up)override{auto& l=lists_.at(w);if(l.rows.empty())return;SetHoverRow(w,std::clamp(l.hover+(up?-1:1),0,int(l.rows.size())-1));ScrollRowToVisible(w,l.hover);}
    unsigned HoverItem(unsigned w)override{const auto& l=lists_.at(w);return l.hover<0?0:l.rows.at(l.hover);}
    unsigned GlobalData()override{return global_address;}
    void SaveSettings(unsigned global)override{if(global!=GlobalData())throw std::invalid_argument("Help settings owner");host_.settings_store->Save(host_.settings);}
    void SetListItemImage(unsigned item,unsigned image)override{if(image)throw std::invalid_argument("Help unread image clear");items_.at(item).unread=false;}
    void RequestRedraw(unsigned w)override{(void)Name(w);}
    float ReadFloat(unsigned a)override{for(const auto& [w,l]:lists_)if(a==w+0x800+0x4c0)return l.scroll;throw std::invalid_argument("Help scroll read");}
    void SetHoverRow(unsigned w,int row)override{auto& l=lists_.at(w);if(row<-1||row>=int(l.rows.size()))return;l.hover=row;if(w==Word(0x38))(void)HelpWindow::OnListChanged(Base(),*this);}
    void SetScrollPosition(unsigned bar,float value)override{auto& l=lists_.at(bar-0x800);l.scroll=value;l.ensure.reset();}
    bool IsWindowVisible(unsigned w,bool recursive)override{return view->IsVisible(Name(w),recursive);}
    void InvokeCallback(unsigned callback)override{if(callback==Base()+0x28){HelpWindow::SetVisible(Base(),false,0,*this);return;}if(callback==Base()+0x44){event_[4]=1;(void)HelpWindow::OnKeyDown(callback,event_address,*this);return;}throw std::invalid_argument("Help close callback");}
    std::uint8_t ProcessUiEvents(unsigned,unsigned,unsigned)override{throw std::logic_error("Help named events are dispatched by its creating owner");}
};
RmlSceneHelp::RmlSceneHelp(portable::ChapterHost& host,Rml::Context& context,const std::string& root,portable::UiReader reader,SeedRandom seed)
    :impl_(std::make_unique<Impl>(host,context,root,std::move(reader),std::move(seed))){}
RmlSceneHelp::~RmlSceneHelp()=default;
void RmlSceneHelp::Show(unsigned topic){impl_->Show(topic);}
void RmlSceneHelp::Hide(){if(impl_->Visible())impl_->SetVisible(false);}
bool RmlSceneHelp::Visible()const{return impl_->Visible();}
SceneHelpSnapshot RmlSceneHelp::Snapshot()const{return impl_->Snapshot();}
void RmlSceneHelp::Draw(float dt){impl_->view->Draw(dt);}
void RmlSceneHelp::Key(unsigned key){impl_->view->Key(key);}
void RmlSceneHelp::PointerMove(float x,float y){impl_->view->PointerMove(x,y);}
void RmlSceneHelp::PointerDown(){impl_->view->PointerDown();}
void RmlSceneHelp::PointerUp(){impl_->view->PointerUp();}
void RmlSceneHelp::PointerCancel(){impl_->view->PointerCancel();}
void RmlSceneHelp::Scroll(float delta){impl_->view->Scroll(delta);}
}
