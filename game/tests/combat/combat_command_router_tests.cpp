#include "core/scripting/native_script_event_router.h"
#include <stdexcept>
namespace {
void Check(bool value){if(!value)throw std::runtime_error("typed router assertion");}
}
int main(){
    pal4::NativeScriptEventRouter router;
    int first{},second{},duplicate{},domain{};
    router.ClaimTypedPayloadOwner(&first);
    bool rejected=false;
    try{router.ClaimTypedPayloadOwner(&duplicate);}catch(const std::logic_error&){rejected=true;}
    Check(rejected);
    router.ClaimTypedPayloadOwner(&second,&domain);
    rejected=false;
    try{router.ClaimTypedPayloadOwner(&duplicate,&domain);}catch(const std::logic_error&){rejected=true;}
    Check(rejected);
    const auto inner=router.Subscribe(router.Key("inner"),3,[&](auto p){
        Check(p==2 && router.CurrentTypedPayloadOwner()==&second);
        bool active=false;try{router.ReleaseTypedPayloadOwner(&first);}catch(const std::logic_error&){active=true;}
        Check(active);
    });
    const auto outer=router.Subscribe(router.Key("outer"),3,[&](auto p){
        Check(p==1 && router.CurrentTypedPayloadOwner()==&first);
        (void)router.DispatchTyped("inner",2,&second);
        Check(router.CurrentTypedPayloadOwner()==&first);
    });
    (void)router.DispatchTyped("outer",1,&first);
    Check(router.CurrentTypedPayloadOwner()==nullptr);
    const auto failure=router.Subscribe(router.Key("failure"),3,[&](auto){throw std::runtime_error("expected");});
    rejected=false;
    try{(void)router.DispatchTyped("failure",3,&second);}catch(const std::runtime_error&){rejected=true;}
    Check(rejected && router.CurrentTypedPayloadOwner()==nullptr);
    (void)router.Unsubscribe(failure);
    (void)router.Unsubscribe(inner);(void)router.Unsubscribe(outer);
    router.ReleaseTypedPayloadOwner(&second);router.ReleaseTypedPayloadOwner(&first);
}
