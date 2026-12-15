#include "rmlui_title_quiz.h"
#include "ui/game/pal_test_window.h"
#include "ui/game/pal_test_window_actions.h"
#include "ui/game/pal_test_window_question_flow.h"
#include "ui/game/pal_test_window_question_display.h"
#include "ui/game/pal_test_window_member_events.h"
#include "ui/game/pal_test_window_answer_input.h"
#include "ui/game/ui_navigation_list.h"
#include "ui/game/control_page_view.h"
#include "ui/game/dialog_layout.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {
class RmlTitleQuiz::State final :
    public IPalTestWindowActionsRuntime, public IPalTestWindowQuestionFlowRuntime,
    public IPalTestWindowQuestionDisplayRuntime, public IPalTestWindowMemberEventRuntime,
    public IPalTestWindowAnswerInput, public IUiNavigationHoverRuntime,
    public std::enable_shared_from_this<State> {
    struct Question {unsigned id,answer,category;std::array<unsigned,4> texts;};
    struct Control {std::string name;unsigned id{};};
    unsigned activity_{};
    bool closed_{};
    std::shared_ptr<portable::ControlPageView> view_;
    QuizServices services_;
    std::function<void()> close_;
    PalTestWindowState state_;
    std::map<unsigned,Control> controls_;
    std::vector<Question> records_;
    std::map<unsigned,std::string> strings_;
    std::map<unsigned,std::string> results_;
    std::vector<unsigned> questions_;
    std::array<unsigned,3> buttons_{};
    std::array<unsigned,8> event_{};
    bool shown_{},captured_category_{};
    static constexpr unsigned kTable=0x200000u,kRecords=0x300000u;
    unsigned EventAddress()const{return 0x100000u;}
    unsigned Nav()const{return Address()+40u;}
    unsigned Answers()const{return Address()+132u;}
    unsigned ControlId(std::string_view name)const{
        const auto f=std::find_if(controls_.begin(),controls_.end(),[&](const auto& c){return c.second.name==name;});return f==controls_.end()?0:f->first;
    }
    bool Category(std::string_view name)const{return name=="BtnHistory"||name=="BtnStory"||name=="BtnWorld";}
    void SyncCollection(){const auto begin=questions_.empty()?0u:0x600000u;
        state_.Write(0x6cu,begin);state_.Write(0x70u,begin+unsigned(questions_.size()*4));state_.Write(0x74u,begin+unsigned(questions_.size()*4));}
    class Lifetime final:public IPalTestWindowRuntime {
        State& owner_;
        [[noreturn]] static void Foreign(){throw std::logic_error("quiz ordinary view owns layout and storage");}
    public:
        explicit Lifetime(State& owner):owner_(owner){}
        void LoadLayout(PalTestWindowState&,unsigned,unsigned,unsigned)override{Foreign();}
        void ConstructMember(PalTestWindowState&)override{Foreign();}
        void InitializeControls(PalTestWindowState&)override{Foreign();}
        void CleanupNameBlock(PalTestWindowState&)override{Foreign();}
        void CleanupMember(PalTestWindowState&)override{Foreign();}
        void DestroyDialogBase(PalTestWindowState&)override{Foreign();}
        void Free(unsigned)override{Foreign();}
        void SetParent(PalTestWindowState&,std::uint8_t showing,unsigned parent)override{
            if(parent)throw std::invalid_argument("quiz page parent");owner_.shown_=showing!=0;owner_.view_->SetPresented(owner_.shown_);
        }
        void ResetUI(PalTestWindowState&)override{owner_.ResetQuestions();}
        unsigned FrameManager()override{return 0;}
        void InsertActive(unsigned array,unsigned member)override{(void)owner_.InsertActive(array,member);}
        void RemoveActive(unsigned array,unsigned member)override{(void)owner_.RemoveActive(array,member);}
        void SetCurrentQuestion(PalTestWindowState& state,unsigned category)override{owner_.SetCurrentQuestion(state,category);}
        void UpdateSystemDialogVisibility(unsigned manager,unsigned id)override{
            if(manager||id!=11)throw std::invalid_argument("quiz source tutorial");owner_.services_.tutorial(id);
        }
    } lifetime_{*this};
    void Input(const portable::ControlPointerEvent& e){const auto keep=shared_from_this();
        const auto id=ControlId(e.control);if(!id)return;event_={};event_[2]=id;
        if(e.kind==portable::ControlPointerEvent::Kind::move&&Category(e.control))
            (void)UiNavigationList::OnHoveredAndNotify(Nav(),EventAddress(),*this);
        if(e.kind!=portable::ControlPointerEvent::Kind::activate)return;
        if(e.control=="BtnClose")close_();
        else if(e.control=="BtnOk")(void)PalTestWindowActions::OnOK(state_,*this);
        else if(Category(e.control))(void)PalTestWindowActions::OnCategoryClick(state_,EventAddress(),*this);
    }
    void MouseUp(std::string_view name){if(!shown_||!Category(name))return;event_={};event_[2]=ControlId(name);
        (void)UiNavigationList::OnHoveredAndTrack(Nav(),EventAddress(),*this);}
public:
    State(std::shared_ptr<portable::ControlPageView> view,std::span<const portable::OriginalQuizQuestion> records,
          const portable::TextCatalog& results,QuizServices services)
        :view_(std::move(view)),services_(std::move(services)),close_([this]{closed_=true;}) {
        if(!view_||!services_.completion_flag||!services_.save_settings||!services_.sound||!services_.result||!services_.tutorial)
            throw std::invalid_argument("quiz requires real page/game services");
        const char* categories[]{"BtnHistory","BtnStory","BtnWorld"};
        for(unsigned i=0;i<3;++i){const auto c=(i+1)*0x1000u;controls_.emplace(c,Control{categories[i],i});buttons_[i]=c;state_.Write(0x4cu+i*4,c);}
        for(unsigned i=0;i<3;++i){const auto c=(i+4)*0x1000u;controls_.emplace(c,Control{"StaticAnswer"+std::to_string(i+1),i});state_.Write(0x58u+i*4,c);view_->SetTextColour(controls_.at(c).name,0xff000000u);}
        controls_.emplace(0x7000u,Control{"BtnOk"});state_.Write(0x48u,0x7000u);
        controls_.emplace(0x8000u,Control{"BtnClose"});state_.Write(0x44u,0x8000u);
        controls_.emplace(0x9000u,Control{"EditQuestion"});state_.Write(0x40u,0x9000u);
        controls_.emplace(0xa000u,Control{"PanelQuestion"});state_.Write(0x64u,0xa000u);state_.Write(0x88u,Address());
        state_.Write(0x30u,0x700000u);state_.Write(0x34u,0x70000cu);state_.Write(0x38u,0x70000cu);
        for(const auto& row:records){Question q{row.id,row.right_answer,row.category,{}};
            for(unsigned i=0;i<4;++i){const auto token=0x500000u+unsigned(strings_.size()+1u)*0x100u;strings_.emplace(token,row.text[i]);q.texts[i]=token;}records_.push_back(q);}
        if(records_.empty())throw std::runtime_error("quiz source questions missing");
        for(unsigned id:{215u,216u}){const auto it=results.find(id);if(it==results.end())throw std::runtime_error("quiz result source text missing");results_.emplace(id,it->second);}
    }
    void Bind(){const std::weak_ptr<State> weak=shared_from_this();
        view_->BindInput([weak](const auto& e){if(auto self=weak.lock())self->Input(e);});
        view_->BindKeyInput([weak](unsigned code){if(auto self=weak.lock())self->Key(self->activity_,code);});
        view_->BindPointerRelease([weak](const auto& e){if(auto self=weak.lock()){
            if(e.control.starts_with("StaticAnswer")){self->event_={};self->event_[2]=self->ControlId(e.control);(void)PalTestWindowActions::OnAnswerClick(self->state_,self->EventAddress(),*self);}
            else if(!self->captured_category_)self->MouseUp(e.control);
        }});
        view_->BindGestureInput([weak](const auto& e){if(auto self=weak.lock();self&&self->Category(e.control)){
            self->captured_category_=e.phase==portable::ControlGestureEvent::Phase::press;
            if(e.phase==portable::ControlGestureEvent::Phase::release)self->MouseUp(e.control);
        }});
    }
    void Unbind(){view_->BindInput({});view_->BindKeyInput({});view_->BindPointerRelease({});view_->BindGestureInput({});captured_category_=false;Visible(false);}
    unsigned Address()const{return 0x800000u;}
    bool Owns(unsigned member)const{return member==Nav()||member==Answers();}
    void Visible(bool value){if(shown_!=value)PalTestWindow::SetVisible(state_,Address(),std::uint8_t(value),0,lifetime_);}
    void Draw(float dt){view_->Draw(dt);}
    void InputKey(unsigned code){(void)Key(activity_,code);}
    void PointerMove(float x,float y){view_->PointerMove(x,y);}
    void PointerDown(){view_->PointerDown();}
    void PointerUp(){view_->PointerUp();}
    void PointerCancel(){view_->PointerCancel();}
    bool TakeClose(){return std::exchange(closed_,false);}
    QuizSnapshot Snapshot(){
        const bool panel=shown_ && view_->IsVisible("PanelQuestion");
        return {shown_,panel,state_.Read(0x80u),state_.Read(0x78u),static_cast<unsigned>(questions_.size()),
                panel?PalTestWindowQuestionDisplay::SelectedAnswerIndex(state_,*this):-1};
    }
    unsigned ActivityCallback(unsigned member,unsigned slot){if(!Owns(member)||(slot!=12&&slot!=16&&slot!=20))throw std::invalid_argument("quiz activity callback");
        return member==Answers()?1:slot==20?UiNavigationList::RedrawAll(member,*this):UiNavigationList::SelectCurrent(member,*this);}
    bool Key(unsigned member,unsigned code){if(!shown_||!Owns(member))return false;
        if(member==Answers())return PalTestWindowAnswerInput::Handle(code,*this);
        event_={};event_[4]=code;return PalTestWindowMemberEvents::OnEvent(member,EventAddress(),*this)!=0;
    }
    unsigned ReadWord(unsigned address)override{
        const auto e=EventAddress();if(address>=e&&address<e+sizeof(event_)&&!((address-e)%4))return event_[(address-e)/4];
        if(address==0xa0u)return kTable;if(address==kTable+0x60u)return kRecords;if(address==kTable+0x64u)return kRecords+unsigned(records_.size())*0x4cu;
        if(address>=kRecords&&address<kRecords+records_.size()*0x4cu){const auto off=(address-kRecords)%0x4cu;const auto& q=records_.at((address-kRecords)/0x4cu);
            if(off==0x48)return q.category;if(off==0x44)return q.answer;
            for(unsigned i=0;i<4;++i)if(off==8+i*16)return q.texts[i];throw std::invalid_argument("quiz record field");}
        const auto owner=Address();if(address>=owner&&address<owner+state_.bytes.size()&&!((address-owner)%4))return state_.Read(address-owner);
        const auto nav=state_.Read(0x30u);if(address>=nav&&address<nav+12&&!((address-nav)%4))return buttons_[(address-nav)/4];
        const auto begin=state_.Read(0x6cu);if(begin&&address>=begin&&address<state_.Read(0x70u)&&!((address-begin)%4))return questions_.at((address-begin)/4);
        const auto token=address&~0xfffu;if(address-token==0x118u)return controls_.at(token).id;
        throw std::out_of_range("quiz read outside adapter-owned state");
    }
    void WriteWord(unsigned address,unsigned value)override{if(address!=Address()+0x3cu)throw std::invalid_argument("quiz navigation index");state_.Write(0x3cu,value);}
    std::uint8_t ReadByte(unsigned address)override{const auto token=address-0x4b2u;return view_->IsSelected(controls_.at(token).name)?1:0;}
    void WriteByte(unsigned address,std::uint8_t value)override{view_->SetHighlighted(controls_.at(address-1201u).name,value!=0);}
    unsigned GameDB()override{return 0;}
    void ResetQuestionCollection(PalTestWindowState&)override{questions_.clear();SyncCollection();}
    void AppendQuestion(PalTestWindowState&,unsigned record)override{questions_.push_back(record);SyncCollection();}
    void SetEnabled(unsigned control,bool value)override{view_->SetEnabled(controls_.at(control).name,value);}
    void SetVisible(unsigned control,bool value)override{view_->SetVisible(controls_.at(control).name,value);}
    void SetSelected(unsigned control,bool value)override{view_->SetSelected(controls_.at(control).name,value);}
    void SetText(unsigned control,std::u32string_view value)override{view_->SetText(controls_.at(control).name,portable::EncodeDialogUtf8(value));}
    std::string ReadCString(unsigned address)override{return strings_.at(address);}
    std::string ConvertToUtf8(std::string_view text)override{return std::string(text);}
    void SetCurrentQuestion(PalTestWindowState& state,unsigned category)override{(void)PalTestWindowQuestionFlow::SetCurrentQuestion(state,Address(),category,*this);}
    void UpdateQuestionAndAnswers(PalTestWindowState& state)override{PalTestWindowQuestionDisplay::Update(state,*this);}
    void ProcessAnswer(PalTestWindowState& state)override{(void)PalTestWindowQuestionFlow::ProcessAnswer(state,Address(),*this);}
    unsigned SelectedAnswerIndex(PalTestWindowState& state)override{return unsigned(PalTestWindowQuestionDisplay::SelectedAnswerIndex(state,*this));}
    void SetSelectedAnswer(PalTestWindowState& state,unsigned index)override{PalTestWindowQuestionDisplay::SetSelectedAnswer(state,index,*this);}
    unsigned FrameManager()override{return 0;}
    unsigned InsertActive(unsigned array,unsigned member)override{if(array!=0x134u||!Owns(member))throw std::invalid_argument("quiz insert activity");return (activity_=member,1u);}
    unsigned RemoveActive(unsigned array,unsigned member)override{if(array!=0x134u||!Owns(member))throw std::invalid_argument("quiz remove activity");return (activity_=(member==Nav()?0u:Nav()),1u);}
    void SetCompletionFlag(unsigned offset,unsigned value)override{services_.completion_flag(offset,value);}
    void SaveSettings()override{services_.save_settings();}
    void PlayMusic(std::string_view name,bool source_flag)override{services_.sound(name,source_flag);}
    std::string_view TriggerItemText(unsigned id)override{return results_.at(id);}
    unsigned ShowCommonDialog(unsigned manager,std::string_view text,float x,float y,unsigned mode,unsigned flags)override{
        if(manager)throw std::invalid_argument("quiz result manager");return services_.result(text,x,y,mode,flags);
    }
    std::uint8_t HandleKeyEvent(unsigned member,unsigned event)override{return UiNavigationList::HandleKey(member,event,*this);}
    void CloseWithDefaultEventArgs(unsigned owner)override{if(owner!=Address())throw std::invalid_argument("quiz close owner");close_();}
    void ResetQuestions()override{(void)PalTestWindowQuestionFlow::ResetUI(state_,Address(),*this);}
    void RemoveAnswerActivity()override{(void)(activity_=Nav());}
    std::int32_t SelectedAnswer()override{return PalTestWindowQuestionDisplay::SelectedAnswerIndex(state_,*this);}
    void SelectAnswer(std::int32_t index)override{SetSelectedAnswer(state_,unsigned(index));}
    void ConfirmAnswer()override{MouseAtCenter(state_.Read(0x48u));}
    bool IsDisabled(unsigned control)override{return !view_->IsEnabled(controls_.at(control).name);}
    bool IsVisible(unsigned control)override{return view_->IsVisible(controls_.at(control).name);}
    void SetButtonSelected(unsigned control,bool value)override{view_->SetSelected(controls_.at(control).name,value);}
    void RequestRedraw(unsigned control)override{(void)controls_.at(control);}
    unsigned InvokeCycle(unsigned member,unsigned slot,unsigned previous)override{
        if(member!=Nav())throw std::invalid_argument("quiz navigation owner");if(slot==24)return UiNavigationList::CycleNext(member,previous,*this);if(slot==28)return UiNavigationList::CyclePrevious(member,previous,*this);throw std::invalid_argument("quiz cycle");}
    void MouseAtCenter(unsigned control)override{const auto r=view_->Rectangle(controls_.at(control).name);view_->PointerMove(r[0]+r[2]/2,r[1]+r[3]/2);view_->PointerDown();view_->PointerUp();}
    unsigned UiManager()override{return 0;}
    void NotifyHoverHandlers(unsigned array)override{if(array!=0x134u)throw std::invalid_argument("quiz hover activity");(void)UiNavigationList::SelectCurrent(Nav(),*this);}
    unsigned InvokeList(unsigned member,unsigned slot)override{
        if(member!=Nav())throw std::invalid_argument("quiz hover owner");if(slot==32)return UiNavigationList::OnHoveredAndNotify(member,EventAddress(),*this);if(slot==36)return UiNavigationList::OnHoveredAndTrack(member,EventAddress(),*this);throw std::invalid_argument("quiz hover callback");}
};
RmlTitleQuiz::RmlTitleQuiz(std::shared_ptr<portable::ControlPageView> view,std::span<const portable::OriginalQuizQuestion> records,const portable::TextCatalog& results,QuizServices services)
    :state_(std::make_shared<State>(std::move(view),records,results,std::move(services))){state_->Bind();}
RmlTitleQuiz::~RmlTitleQuiz(){state_->Unbind();}
void RmlTitleQuiz::Open(){state_->Visible(true);}
void RmlTitleQuiz::Draw(float dt){state_->Draw(dt);}
void RmlTitleQuiz::Key(unsigned code){state_->InputKey(code);}
void RmlTitleQuiz::PointerMove(float x,float y){state_->PointerMove(x,y);}
void RmlTitleQuiz::PointerDown(){state_->PointerDown();}
void RmlTitleQuiz::PointerUp(){state_->PointerUp();}
void RmlTitleQuiz::PointerCancel(){state_->PointerCancel();}
bool RmlTitleQuiz::TakeClose(){return state_->TakeClose();}
QuizSnapshot RmlTitleQuiz::Snapshot()const{return state_->Snapshot();}
}
