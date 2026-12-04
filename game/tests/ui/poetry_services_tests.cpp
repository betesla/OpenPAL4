#include "ui/game/poetry.h"
#include <array>

#include <functional>
#include <stdexcept>

using namespace pal4::portable;
void Check(bool value){if(!value)throw std::runtime_error("poetry service contract");}
struct Next final : IScriptContextServices {
    ScriptResponse Invoke(const ScriptRequest&) override {throw std::logic_error("unexpected call");}
};
struct Presentation final : IPoetryPresentation {
    std::array<float,28> alpha{};std::function<void()> callback;
    float remaining{};bool open{},visible{},enabled{};unsigned id{},pauses{};
    void Open(std::uint32_t value) override {Check(!open);id=value;open=true;}
    void Close() override {open=visible=false;}
    void SetVisible(bool v) override {visible=v;}
    bool Visible() const override {return visible;}
    void SetEnabled(bool v) override {enabled=v;}
    void SetAlpha(std::uint32_t i,float v) override {alpha.at(i)=v;}
    float Alpha(std::uint32_t i) const override {return alpha.at(i);}
    void ScheduleReset(float delay,std::function<void()> f) override {Check(!callback);remaining=delay;callback=std::move(f);++pauses;}
    void CancelReset() override {callback={};}
    void Tick(float elapsed){if(callback && (remaining-=elapsed)<0){auto f=std::move(callback);callback={};f();}}
};
int main(){
    Next next;Presentation ui;PoetryServices service(next,ui);
    ScriptCall call{314,0,{std::int32_t(1),true}};const ScriptToken token{7,9};
    Check(service.Invoke({token,call}).suspend && ui.open && ui.visible && !ui.enabled && ui.id==1);
    Check(ui.alpha[0]==0 && ui.alpha[27]==0);
    service.Advance(.1);Check(ui.alpha[0]>.09f && ui.alpha[0]<.11f && ui.alpha[1]==0);
    std::optional<ScriptToken> completed;
    for(unsigned i=0;i<1000 && !completed;++i){ui.Tick(.1f);completed=service.Advance(.1);}
    Check(completed && *completed==token && !ui.visible && ui.pauses==4);
    call.arguments[1]=false;Check(!service.Invoke({token,call}).suspend && ui.visible);
    service.Cancel();Check(!ui.open && !ui.callback);
}
