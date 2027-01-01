#include "ui/game/mission_page.h"
#include "ui/game/native_mission_view_binding.h"
#include "ui/game/mission_window_input.h"
#include "ui/game/mission_window_quest_list.h"
#include "ui/game/mission_window_details_panel.h"
#include "ui/game/mission_window_story_selection.h"
#include "ui/game/mission_window_quest_image.h"
#include <algorithm>
#include <map>

namespace pal4::portable {
struct MissionPage::Impl final:IMissionWindowLifecycleRuntime,IMissionWindowVisibilityRuntime,
    IMissionWindowCallbacksRuntime,IMissionWindowListRuntime,IMissionWindowQuestListRuntime,
    IMissionWindowInputRuntime,IMissionWindowTabRuntime,IUiNavigationRuntime {
    static constexpr unsigned object=0x1000,event=0x3000,range=0x8000,manager=0x9000;
    NativeMissionViewBinding binding;MissionPageServices services;MissionWindowState state;
    std::map<unsigned,unsigned> words;std::map<unsigned,std::uint8_t> bytes;
    std::vector<unsigned> navigation,activity;unsigned next{0x100000},mouse_window{};
    bool shown{},publishing{},records_live{};std::string description;
    struct Detail final:IMissionWindowDetailsPanelRuntime,IMissionWindowStorySelectionRuntime,IMissionWindowQuestImageRuntime {
        Impl& p;std::optional<std::string> image;
        explicit Detail(Impl& owner):p(owner){}
        const OriginalMission& Mission(unsigned token){const auto rows=p.services.missions();if(!token||token>rows.size())throw std::out_of_range("Mission detail record");return rows[token-1];}
        unsigned HoverItem(unsigned w)override{return p.binding.HoverItem(w);}
        unsigned ItemId(unsigned item,unsigned offset)override{if(offset!=0x138)throw std::invalid_argument("Mission item field");return p.binding.ItemId(item);}
        unsigned FindMission(unsigned id)override{const auto rows=p.services.missions();for(unsigned i=0;i<rows.size();++i)if(rows[i].id==id)return i+1;return 0;}
        unsigned FindChapter(unsigned id)override{const auto rows=p.services.chapters();for(unsigned i=0;i<rows.size();++i)if(unsigned(rows[i].id)==id)return i+1;return 0;}
        unsigned RecordId(unsigned token)override{const auto rows=p.services.chapters();if(!token||token>rows.size())throw std::out_of_range("chapter detail record");return unsigned(rows[token-1].id);}
        std::int32_t RowCount(unsigned w)override{return std::int32_t(p.binding.RowCount(w));}
        unsigned GridItem(unsigned w,unsigned row,unsigned column)override{if(column)throw std::out_of_range("Mission column");return p.binding.Grid(w,row);}
        void SetHoverRow(unsigned w,unsigned row)override{p.binding.Hover(w,int(row));}
        void ScrollRowToTop(unsigned w,unsigned row)override{p.binding.Flush(w);p.binding.view->ScrollListRow(p.binding.controls.Name(w),row,true);}
        unsigned FirstSelectedItem(unsigned w)override{return p.binding.SelectedItem(w);}
        void ScrollRowToVisible(unsigned w,unsigned row)override{p.ScrollRowToVisible(w,row);}
        float StoryScrollPosition(unsigned w)override{return p.StoryScrollPosition(w);}
        void SetStoryScrollPosition(unsigned w,float value)override{p.SetStoryScrollPosition(w,value);}
        void SetVisible(unsigned w,bool value)override{p.SetVisible(w,value);}
        std::string QuestDescription(unsigned token,unsigned offset)override{if(offset!=0x38)throw std::invalid_argument("Mission description field");return Mission(token).description;}
        std::string ConvertToUtf8(std::string_view text)override{return std::string(text);}
        void SetText(unsigned w,std::string_view text)override{p.description=text;p.binding.controls.Text(w,text);}
        unsigned LoadQuestImage(unsigned token)override{image.reset();return MissionWindowQuestImage::Load(token,*this);}
        void SetImage(unsigned w,unsigned token)override{p.binding.view->SetFileImage(p.binding.controls.Name(w),token?image:std::nullopt);}
        unsigned ImageFlag(unsigned token,unsigned offset)override{if(offset!=0x2c)throw std::invalid_argument("Mission picture flag");return unsigned(Mission(token).picture.size());}
        std::string ImageKey(unsigned token,unsigned offset)override{if(offset!=0x28)throw std::invalid_argument("Mission picture key");return Mission(token).picture;}
        void PreparePkFileManager()override{} // UiReader owns each packed-resource read.
        void CleanupPkFileManager()override{}
        bool ImagesetPresent(std::string_view)override{return false;}
        void CreateImagesetFromImageFile(std::string_view,std::string_view file,std::string_view group)override{
            if(!group.empty())throw std::invalid_argument("Mission picture group");std::string path(file);std::replace(path.begin(),path.end(),'\\','/');
            if(!path.starts_with("gamedata/ui/quest/"))throw std::invalid_argument("Mission picture path");image=path.substr(12);
        }
        unsigned GetImageset(std::string_view)override{return 1;}
        void SetAutoScalingEnabled(unsigned,bool)override{}
        unsigned GetImage(unsigned,std::string_view name)override{if(name!="full_image"||!image)throw std::invalid_argument("Mission picture identity");return 1;}
    } details{*this};
    Impl(std::shared_ptr<ControlPageView> view,UiReader reader,MissionPageServices s):binding(std::move(view),reader),services(std::move(s)){
        if(!services.assigned||!services.missions||!services.chapters||!services.story||!services.trigger||!services.event||!services.tutorial)
            throw std::invalid_argument("Mission page requires game services");
        DialogAssets source(std::move(reader));unsigned id=0x10000;
        for(const auto& c:source.ControlTree("MissionWindow")){binding.controls.RegisterWindow(id,c.name);id+=0x1000;}
        try{
            (void)MissionWindowLifecycle::Construct(state,0,*this);
            binding.view->SetInputBlocker("Root",false);
            binding.view->SetInputBlocker("ImgDisusedMask",true);
            binding.view->BindInput([this](const auto& e){Pointer(e);});
            binding.view->BindPointerRelease([this](const auto& e){if(shown&&(e.control=="BtnMission"||e.control=="BtnScenario")){
                mouse_window=binding.controls.Window(e.control);(void)UiNavigationList::ForwardMouseButtonUp(object+0x28,*this);
            }});
            binding.view->SetPresented(false);
        }catch(...){Unbind();throw;}
    }
    void Unbind(){binding.view->BindInput({});binding.view->BindPointerRelease({});binding.view->SetPresented(false);}
    ~Impl(){try{if(shown)Visible(false);Unbind();}catch(...) {}}
    void Image(const MissionWindowState& s){if(&s!=&state)throw std::invalid_argument("Mission state owner");}
    void Flush(){for(auto offset:{0x54u,0x58u})binding.Flush(state.Read(offset));}
    void Visible(bool value){
        MissionWindowVisibility::Set(state,value?1:0,0,*this);
        // The original decoration events attach children to the page. Separate
        // backend documents need the page brought forward after those events;
        // a fixed global topmost level would cover later tutorial/modal pages.
        // Re-presenting retains the open view and never repeats game events.
        binding.view->SetPresented(value);Flush();
    }
    void LoadLayout(MissionWindowState& s,unsigned name,unsigned a,unsigned b)override{Image(s);if(name||a||b)throw std::invalid_argument("Mission layout");s.Write(0x24,binding.controls.Window("Root"));}
    void InitializeMember(MissionWindowState& s)override{Image(s);(void)UiNavigationList::Construct(object+0x28,*this);}
    unsigned ObjectAddress(const MissionWindowState& s)override{Image(s);return object;}
    unsigned FindWindow(std::string_view name,bool)override{constexpr std::string_view prefix="MissionWindow/";if(!name.starts_with(prefix))throw std::invalid_argument("Mission source control");return binding.controls.Window(name.substr(prefix.size()));}
    void SetAlwaysOnTop(unsigned w,bool value)override{binding.view->SetAlwaysOnTop(binding.controls.Name(w),value);}
    void Subscribe(unsigned w,MissionWindowEvent kind,unsigned handler,unsigned owner,unsigned size,unsigned table)override{
        if(!binding.controls.Owns(w)||owner!=object||size!=24||table!=MissionWindowLifecycle::kCallbackVtable)throw std::invalid_argument("Mission callback");
        if(kind==MissionWindowEvent::Clicked&&handler!=0x46fdd0&&handler!=0x46fe10)throw std::invalid_argument("Mission tab handler");
    }
    void Fixed(unsigned w,bool value){if(value||!binding.controls.Owns(w))throw std::invalid_argument("Mission fixed list");}
    void SetUserColumnSizing(unsigned w,bool value)override{Fixed(w,value);}
    void SetUserColumnDragging(unsigned w,bool value)override{Fixed(w,value);}
    void SetUserSortControl(unsigned w,bool value)override{Fixed(w,value);}
    void SetListHeaderByte(unsigned w,unsigned offset,std::uint8_t value)override{if(offset!=1239)throw std::invalid_argument("Mission header field");binding.Header(w,value!=0);}
    unsigned ColumnCount(unsigned w)override{return binding.ColumnCount(w);}
    void RemoveColumn(unsigned w,unsigned i)override{binding.RemoveColumn(w,i);}
    void ResetList(unsigned w)override{binding.Reset(w);}
    std::string TriggerTitle(unsigned id)override{return services.trigger(id);}
    std::string ConvertToUtf8(std::string_view text)override{return std::string(text);} // Decoded once at CPK boundary.
    void AddColumn(unsigned w,std::string_view title,unsigned id,float width)override{if(id)throw std::invalid_argument("Mission column id");binding.Column(w,title,width);}
    void SetEnabled(unsigned w,bool value)override{binding.controls.Enabled(w,value);}
    void SetupMouseHandlers(MissionWindowState& s,unsigned w)override{Image(s);(void)UiNavigationList::SetupMouseHandlers(object+0x28,w,*this);}
    void DestroyMember(MissionWindowState& s)override{Image(s);navigation.clear();activity.clear();}
    void DestroyDialogBase(MissionWindowState& s)override{Image(s);binding.view->SetPresented(false);}
    void SetParent(MissionWindowState& s,std::uint8_t value,unsigned parent)override{Image(s);if(parent||value>1)throw std::invalid_argument("Mission parent");shown=value!=0;binding.view->SetPresented(shown);if(!shown)binding.view->PointerCancel();}
    void ProcessUiEvent(unsigned key,unsigned a,unsigned b)override{
        if(key==0x8b13a0){if(b!=state.Read(0x24))throw std::invalid_argument("Mission decoration parent");b=0;}
        services.event(key,a,b);
    }
    void SetVisible(unsigned w,bool value)override{binding.controls.Visible(w,value);}
    void SetImage(unsigned w,std::string_view set,std::string_view name)override{binding.controls.Image(w,set,name);}
    void SetCaptionVariant(unsigned w,unsigned value)override{binding.controls.Variant(w,value);}
    void SetSelected(unsigned w,bool value)override{binding.controls.Selected(w,value);}
    void InsertActiveMember(MissionWindowState& s,unsigned offset)override{
        Image(s);if(offset!=0x28&&offset!=0x40&&offset!=0x48)throw std::invalid_argument("Mission activity member");
        std::erase(activity,offset);activity.push_back(offset);if(offset==0x28)(void)UiNavigationList::SelectCurrent(object+offset,*this);
    }
    void RemoveActiveMember(MissionWindowState& s,unsigned offset)override{Image(s);std::erase(activity,offset);}
    void PopulateMissionList(MissionWindowState& s)override{Image(s);MissionWindowList::Populate(state,*this);Flush();}
    void PopulateQuestList(MissionWindowState& s)override{Image(s);MissionWindowQuestList::Populate(state,*this);Flush();}
    void UpdateSystemDialogVisibility(unsigned key)override{services.tutorial(key);}
    void UpdateDetailsPanel(MissionWindowState& s)override{Image(s);MissionWindowDetailsPanel::Update(state,details);}
    void HandleMouseEvent(unsigned w)override{
        if(binding.controls.Disabled(w)||!binding.controls.Visible(w))return;
        const auto& name=binding.controls.Name(w);
        if(name=="BtnMission")(void)MissionWindowCallbacks::OpenMission(state,*this);
        else if(name=="BtnScenario")(void)MissionWindowCallbacks::OpenQuest(state,*this);
        else if(name!="ImgDisusedMask")throw std::invalid_argument("Mission activation target");
    }
    MissionRecordSlots LoadMissionRecords()override{if(records_live)throw std::logic_error("Mission records reentered");auto records=services.assigned();records_live=true;return records;}
    void ReleaseMissionRecords()override{records_live=false;}
    void AddRow(unsigned w,unsigned id)override{if(id)throw std::invalid_argument("Mission row id");binding.AddRow(w);}
    unsigned CreateItem(unsigned w,std::string_view text,unsigned size,unsigned table)override{
        if(size!=MissionWindowList::kItemBytes||table!=MissionWindowList::kItemVtable)throw std::invalid_argument("Mission item type");return binding.Create(w,text,false);
    }
    void WriteItemId(unsigned item,unsigned id)override{binding.Id(item,id);}
    void WriteItemEnabled(unsigned item,bool value)override{binding.Dimmed(item,value);}
    unsigned RowCount(unsigned w)override{return binding.RowCount(w);}
    void SetItem(unsigned w,unsigned item,unsigned column,unsigned row)override{if(column)throw std::invalid_argument("Mission grid column");binding.Set(w,item,row);}
    void SetHoverRow(unsigned w,int row)override{binding.Hover(w,row);}
    void SetHoverRow(unsigned w,unsigned row)override{binding.Hover(w,int(row));}
    void SetMissionPanelVisibility(MissionWindowState& s,bool value)override{Image(s);MissionWindowVisibility::SetMissionPanel(state,value,static_cast<IMissionWindowVisibilityRuntime&>(*this));}
    float AbsoluteColumnWidth(unsigned w,unsigned index)override{if(index)throw std::invalid_argument("Mission column index");return binding.Snapshot(w).column_width;}
    std::int32_t StoryVisibilityLimit()override{return services.story();}
    std::vector<MissionQuestRecord> LoadQuestRecords()override{std::vector<MissionQuestRecord> result;for(const auto& r:services.chapters())result.push_back({r.id,r.title,r.description});return result;}
    void ReleaseQuestRecords()override{}
    unsigned CreatePlainItem(unsigned w,std::string_view text,unsigned size,unsigned table)override{return CreateItem(w,text,size,table);}
    unsigned CreateRichItem(std::string_view text,float,unsigned size)override{if(size!=MissionWindowQuestList::kRichItemBytes)throw std::invalid_argument("Mission rich item type");return binding.Create(state.Read(0x58),text,true);}
    void ScrollRowToVisible(unsigned w,unsigned row)override{binding.Flush(w);binding.view->ScrollListRow(binding.controls.Name(w),row,false);}
    bool HasHoverItem(unsigned w)override{return binding.HoverItem(w)!=0;}
    int HoverRow(unsigned w)override{return binding.Snapshot(w).hover;}
    void MoveHover(unsigned w,bool down)override{binding.Hover(w,HoverRow(w)+(down?1:-1),true);}
    float StoryScrollPosition(unsigned w)override{return binding.Snapshot(w).scroll;}
    void SetStoryScrollPosition(unsigned w,float value)override{binding.view->SetListScroll(binding.controls.Name(w),value);}
    void RequestRedraw(unsigned)override{}
    void HideMissionWindow(MissionWindowState& s)override{Image(s);Visible(false);}
    void DispatchTabEvent(unsigned key,unsigned a,unsigned b)override{services.event(key,a,b);}
    unsigned ReadWord(unsigned a)override{
        if(a>=object&&a-object<=state.bytes.size()-4)return state.Read(a-object);
        if(a>=range&&a<range+navigation.size()*4&&(a-range)%4==0)return navigation[(a-range)/4];
        if(a==event+8)return mouse_window;
        return words.at(a);
    }
    void WriteWord(unsigned a,unsigned value)override{if(a>=object&&a-object<=state.bytes.size()-4)state.Write(a-object,value);else words[a]=value;}
    void WriteByte(unsigned a,std::uint8_t value)override{if(a>=object&&a-object<state.bytes.size())state.bytes[a-object]=value;else if(a>=1201&&binding.controls.Owns(a-1201))binding.controls.Hover(a-1201,value!=0);else bytes[a]=value;}
    std::uint8_t ReadByte(unsigned a)override{if(a>=1202&&binding.controls.Owns(a-1202))return binding.controls.Selected(a-1202);return bytes[a];}
    void SetButtonSelected(unsigned w,bool value)override{SetSelected(w,value);}
    bool IsDisabled(unsigned w)override{return binding.controls.Disabled(w);}
    bool IsVisible(unsigned w)override{return binding.controls.Visible(w);}
    unsigned InvokeCycle(unsigned nav,unsigned slot,unsigned previous)override{if(nav!=object+0x28)throw std::invalid_argument("Mission navigation owner");if(slot==24)return UiNavigationList::CycleNext(nav,previous,*this);if(slot==28)return UiNavigationList::CyclePrevious(nav,previous,*this);throw std::invalid_argument("Mission cycle");}
    void MouseAtCenter(unsigned w)override{HandleMouseEvent(w);}
    void AppendWindow(unsigned container,unsigned w)override{if(container!=object+0x2c)throw std::invalid_argument("Mission navigation container");navigation.push_back(w);state.Write(0x30,range);state.Write(0x34,range+unsigned(navigation.size())*4);state.Write(0x38,state.Read(0x34));}
    unsigned Allocate(unsigned size)override{if(size!=12)throw std::invalid_argument("Mission navigation callback size");const auto token=next;next+=0x100;return token;}
    unsigned Subscribe(unsigned w,std::string_view name,unsigned callback)override{
        if(!binding.controls.Owns(w)||ReadWord(callback+8)!=object+0x28||ReadWord(callback)!=0x844100)
            throw std::invalid_argument("Mission navigation subscription owner");
        const auto method=ReadWord(callback+4);
        if(!((name=="MouseMove"&&method==0x4af760)||(name=="MouseButtonUp"&&method==0x4af770)))
            throw std::invalid_argument("Mission navigation subscription method");
        for(unsigned i=0;i<12;i+=4)words.erase(callback+i);return 0;
    }
    unsigned ReleaseSubscription(unsigned reference)override{if(reference)throw std::invalid_argument("Mission ordinary subscription");return 0;}
    unsigned UiManager()override{return manager;}
    void NotifyHoverHandlers(unsigned array)override{if(array!=manager+308)throw std::invalid_argument("Mission activity array");}
    unsigned InvokeList(unsigned nav,unsigned slot)override{if(slot==32)return UiNavigationList::OnHoveredAndNotify(nav,event,*this);if(slot==36)return UiNavigationList::OnHoveredAndTrack(nav,event,*this);throw std::invalid_argument("Mission navigation mouse slot");}
    void Pointer(const ControlPointerEvent& e){
        if(!shown||publishing)return;
        const bool activate=e.kind==ControlPointerEvent::Kind::activate;
        if(e.kind!=ControlPointerEvent::Kind::move&&!activate)return;
        if(e.control=="List"||e.control=="ListStory"){
            if(e.row<0)return;
            if(e.control=="ListStory"){if(activate)MissionWindowStorySelection::HandleClick(state,0,details);}
            else if(activate)(void)MissionWindowCallbacks::ListMouseClick(state,0,static_cast<IMissionWindowCallbacksRuntime&>(*this));
            else (void)MissionWindowCallbacks::HoverChanged(state,0,static_cast<IMissionWindowCallbacksRuntime&>(*this));
            return;
        }
        if(e.control!="BtnMission"&&e.control!="BtnScenario")return;
        mouse_window=binding.controls.Window(e.control);if(IsDisabled(mouse_window))return;
        if(activate)HandleMouseEvent(mouse_window);else (void)UiNavigationList::ForwardMouseMove(object+0x28,*this);
    }
    bool Key(unsigned code){
        if(!shown)return false;words[event+16]=code;
        if(MissionWindowInput::TabShortcut(state,code,*this))return true;
        const auto current=activity.empty()?0x28:activity.back();
        if(current==0x40)return MissionWindowInput::ListKey(state,code,*this)!=0;
        if(current==0x48)return MissionWindowInput::ChapterScrollKey(state,code,*this)!=0;
        return MissionWindowInput::TabKey(state,object+0x28,event,*this,*this)!=0;
    }
};
MissionPage::MissionPage(std::shared_ptr<ControlPageView> view,UiReader reader,MissionPageServices services):impl_(std::make_unique<Impl>(std::move(view),std::move(reader),std::move(services))){}
MissionPage::~MissionPage()=default;
void MissionPage::SetVisible(bool value){impl_->Visible(value);}
bool MissionPage::Key(unsigned code){return impl_->Key(code);}
MissionPageSnapshot MissionPage::Snapshot(){auto& p=*impl_;return {p.shown,p.state.bytes[0x88]!=0,p.activity,p.binding.Snapshot(p.state.Read(0x54)),p.binding.Snapshot(p.state.Read(0x58)),p.description};}
}
