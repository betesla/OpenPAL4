#pragma once
namespace pal4::portable {
class DialogServices;
class DialogueView {
public:
    virtual ~DialogueView()=default;
    virtual void Prepare(DialogServices&)=0;
    // Does not advance the gameplay/typewriter clock; DialogServices owns it.
    virtual bool Draw(DialogServices&,float elapsed)=0;
    virtual void Close()=0;
    virtual void SetPresented(bool)=0;
};
}
