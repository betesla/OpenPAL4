#include "ui/game/poetry.h"
#include "ui/game/poetry_resume_dialog.h"
#include "core/scripting/script_poetry_wait.h"
#include <array>
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>

namespace pal4::portable {
namespace {
void Require(bool ok, const char* message) { if (!ok) throw std::logic_error(message); }
}
struct PoetryServices::Impl final : IPoetryResumeDialogRuntime,
    IScriptPoetryWaitRuntime, IScriptTutorialWaitRuntime {
    static constexpr std::uint32_t owner=0x1000, text=0x2000, windows=0x3000,
        manager=0x4000, executor=0x5000;
    IScriptContextServices& next; IPoetryPresentation& ui;
    std::array<std::uint8_t,184> image{};
    std::array<std::uint8_t,32> text_data{};
    TutorialWaitState wait{}; std::optional<ScriptToken> token;
    bool opened{}, handler{}, closed{};
    Impl(IScriptContextServices& n,IPoetryPresentation& p):next(n),ui(p){}
    std::uint8_t& Byte(std::uint32_t a) {
        if(a>=owner && a<owner+image.size())return image[a-owner];
        if(a>=text && a<text+text_data.size())return text_data[a-text];
        throw std::out_of_range("poetry memory");
    }
    void LoadLayout(std::uint32_t d,std::uint32_t index,std::uint32_t a,std::uint32_t b) override {
        Require(d==owner && !a && !b,"poetry layout arguments");ui.Open(index);opened=true;WriteWord(owner+36,windows);
    }
    void WriteByte(std::uint32_t a,std::uint8_t v) override {Byte(a)=v;}
    std::uint8_t ReadByte(std::uint32_t a) override {return Byte(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v) override {for(unsigned i=0;i<4;++i)Byte(a+i)=static_cast<std::uint8_t>(v>>(i*8));}
    std::uint32_t ReadWord(std::uint32_t a) override {std::uint32_t v=0;for(unsigned i=0;i<4;++i)v|=std::uint32_t(Byte(a+i))<<(i*8);return v;}
    void WriteFloat(std::uint32_t a,float v) override {WriteWord(a,std::bit_cast<std::uint32_t>(v));}
    float ReadFloat(std::uint32_t a) override {return std::bit_cast<float>(ReadWord(a));}
    bool AllocateText(std::uint32_t a,std::uint32_t n,std::uint32_t f) override {Require(a==owner+156 && n+2<=text_data.size() && f==1,"poetry text allocation");text_data={};WriteWord(a+4,text+1);return true;}
    void CopyText(std::uint32_t a,std::string_view s) override {Require(a==owner+156 && s.size()+2<=text_data.size(),"poetry text copy");std::memcpy(text_data.data()+1,s.data(),s.size());}
    void SetTextSize(std::uint32_t a,std::uint32_t n) override {WriteWord(a+8,n);WriteWord(a+12,n+1);Byte(text+1+n)=0;}
    void InitializeTemporaryString() override {}
    void CleanupTemporaryString() override {}
    std::string_view ReadPrefix(std::uint32_t a) override {Require(a==owner+24,"poetry prefix");return {};}
    std::uint32_t GetWindow(std::uint32_t d,std::string_view name) override {
        Require(d==owner && name.size()==4 && name.substr(0,2)=="No" && name[2]>='0' && name[2]<='9' && name[3]>='0' && name[3]<='9',"poetry child name");
        const auto n=unsigned(name[2]-'0')*10+unsigned(name[3]-'0');Require(n>=1 && n<=28,"poetry child index");return windows+n;
    }
    void SetEnabled(std::uint32_t w,bool v) override {Require(w==windows,"poetry root");ui.SetEnabled(v);}
    void SetAlpha(std::uint32_t w,float v) override {Require(w>windows && w<=windows+28,"poetry alpha window");ui.SetAlpha(w-windows-1,v);}
    float GetAlpha(std::uint32_t w) override {Require(w>windows && w<=windows+28,"poetry alpha window");return ui.Alpha(w-windows-1);}
    void ScheduleReset(std::uint32_t d,std::uint32_t n,float delay) override {Require(d==owner && n==owner+156,"poetry timer");ui.ScheduleReset(delay,[this]{PoetryResumeDialog::ResetState(owner,*this);});}
    std::uint32_t CallVirtualSlot4(std::uint32_t d,std::uint32_t visible,std::uint32_t parent) override {Require(d==owner && visible<=1 && !parent,"poetry visibility");ui.SetVisible(visible!=0);return owner;}
    void Free(std::uint32_t p) override {Require(p==text,"poetry text free");}
    std::uint32_t DestructBase(std::uint32_t d) override {Require(d==owner,"poetry destruction");ui.Close();opened=false;return owner;}
    void Retire() {ui.CancelReset();if(opened)(void)PoetryResumeDialog::Destruct(owner,*this);image={};}
    std::uint32_t UiFrameManager() override{return manager;}
    void CreateAndHidePoetryWindow(std::uint32_t m,std::uint32_t id) override {Require(m==manager,"poetry manager");Retire();try{(void)PoetryResumeDialog::Initialize(owner,id,*this);(void)PoetryResumeDialog::Hide(owner,*this);}catch(...){Retire();throw;}}
    std::uint32_t PoetryWindow(std::uint32_t m) override {Require(m==manager,"poetry manager");return opened?owner:0;}
    TutorialWaitState* AllocateWait(std::uint32_t n) override {Require(n==sizeof(wait) && !handler,"poetry wait allocation");wait={};return &wait;}
    std::uint32_t ScriptExecutor() override{return executor;}
    void ConstructWait(TutorialWaitState& s,std::uint8_t mode,std::uint32_t q) override {Require(&s==&wait && mode && q==executor+ScriptPoetryWait::kQueueOffset,"poetry wait construction");closed=false;}
    void FlushWait(TutorialWaitState& s) override {Require(&s==&wait && s.vtable_address==ScriptPoetryWait::kWaitVtable,"poetry wait metadata");}
    std::uint32_t AddHandler(std::uint32_t q,TutorialWaitState* s) override {Require(q==executor+ScriptPoetryWait::kQueueOffset && s==&wait,"poetry wait registration");handler=true;return 1;}
    void ShowTutorial(std::uint32_t,std::uint32_t) override {throw std::logic_error("not a tutorial");}
    std::uint32_t FindFrame(std::uint32_t,std::string_view) override {throw std::logic_error("not a tutorial");}
    bool IsVisible(std::uint32_t f) override {Require(f==owner && opened,"poetry wait frame");return ui.Visible();}
    void CloseWait(TutorialWaitState& s) override {Require(&s==&wait,"poetry wait close");closed=true;}
};
PoetryServices::PoetryServices(IScriptContextServices& n,IPoetryPresentation& p):impl_(std::make_unique<Impl>(n,p)){}
PoetryServices::~PoetryServices(){impl_->Retire();}
void PoetryServices::OnCall(const ScriptRequest& r){impl_->next.OnCall(r);}
ScriptResponse PoetryServices::Invoke(const ScriptRequest& r){
    auto& s=*impl_;if(r.call.system_id!=314)return s.next.Invoke(r);
    Require(r.call.arguments.size()==2 && std::holds_alternative<std::int32_t>(r.call.arguments[0]) && std::holds_alternative<bool>(r.call.arguments[1]),"poetry arguments");
    Require(!s.handler && !s.token,"poetry wait already active");
    const auto id=std::bit_cast<std::uint32_t>(std::get<std::int32_t>(r.call.arguments[0]));
    const auto mode=std::get<bool>(r.call.arguments[1]);(void)ScriptPoetryWait(s).Show(id,mode?1u:0u);
    if(mode){s.token=r.token;return {{},true};}return {};
}
std::optional<ScriptToken> PoetryServices::Advance(double elapsed){
    auto& s=*impl_;if(s.opened && s.ui.Visible())PoetryResumeDialog::Update(Impl::owner,elapsed,s);
    if(!s.token)return {};
    ScriptTutorialWait(s).Update(s.wait);
    if(!s.closed)return {};
    auto token=s.token;s.token.reset();s.handler=false;return token;
}
void PoetryServices::Cancel(){auto& s=*impl_;s.token.reset();s.handler=false;s.closed=false;s.Retire();}
}
