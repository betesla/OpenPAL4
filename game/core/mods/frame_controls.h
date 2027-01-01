#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pal4::mods::controls {
// Platform-neutral input contract: SDL, Android and tools use the same chords.
// Key state, visibility and pause leases belong to one active generation only.
enum Modifier : unsigned { Shift=1, Ctrl=2, Alt=4, Meta=8 };
struct Chord {
    std::string key;
    unsigned modifiers{};
    bool operator==(const Chord&) const=default;
    std::string text() const {
        std::string out;
        if(modifiers&Ctrl)out+="Ctrl+";
        if(modifiers&Alt)out+="Alt+";
        if(modifiers&Shift)out+="Shift+";
        if(modifiers&Meta)out+="Meta+";
        return out+key;
    }
};

inline std::optional<Chord> ParseChord(std::string_view input){
    if(input.empty() || input.size()>64)return {};
    Chord chord;
    for(;;){
        auto end=input.find('+');
        auto token=input.substr(0,end);
        while(token.starts_with(' '))token.remove_prefix(1);
        while(token.ends_with(' '))token.remove_suffix(1);
        if(token.empty())return {};
        std::string name(token);
        for(auto& c:name)if(c>='a' && c<='z')c=char(c-'a'+'A');
        if(end!=input.npos){
            unsigned flag=0;
            if(name=="SHIFT")flag=Shift;
            else if(name=="CTRL" || name=="CONTROL")flag=Ctrl;
            else if(name=="ALT")flag=Alt;
            else if(name=="META" || name=="WIN" || name=="CMD")flag=Meta;
            if(!flag || (flag&chord.modifiers))return {};
            chord.modifiers|=flag;
            input.remove_prefix(end+1);
            continue;
        }
        if(name=="ESC")name="ESCAPE";
        if(name=="RETURN")name="ENTER";
        if(name=="PAGE UP")name="PAGEUP";
        if(name=="PAGE DOWN")name="PAGEDOWN";
        constexpr std::string_view chars="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789[]-=\x60,./;'\\";
        bool valid=name.size()==1 && chars.find(name.front())!=chars.npos;
        valid|=name.size()==2 && name[0]=='F' && name[1]>='1' && name[1]<='9';
        for(auto s:{"F10","F11","F12","SPACE","ENTER","TAB","ESCAPE","UP","LEFT","DOWN","RIGHT",
                    "INSERT","DELETE","HOME","END","PAGEUP","PAGEDOWN","BACKSPACE","PAUSE"})
            valid|=name==s;
        if(!valid)return {};
        chord.key=std::move(name);
        return chord;
    }
}

enum class Layer : unsigned {
    Interface, CombatCommands, CombatSelection, MenuPointer, CombatValues, Results, Count
};
using Mask=std::uint32_t;
constexpr Mask bit(Layer which){return 1u<<static_cast<unsigned>(which);}
constexpr Mask all=bit(Layer::Count)-1;
// Only the render thread's current player publishes a mask. A submitted
// geometry batch may have more specific provenance than the shared HUD.
inline thread_local Mask mask{};
inline thread_local bool pass{};
inline bool visible(Layer layer) noexcept {return !(mask&bit(layer));}
struct Submission {
    bool previous{pass};
    explicit Submission(bool value) noexcept {pass=value;}
    ~Submission(){pass=previous;}
    Submission(const Submission&)=delete;
    Submission& operator=(const Submission&)=delete;
};
struct Pad {
    int x{},y{},w{},h{};
    std::string label;
    bool hit(float a,float b) const noexcept {return a>=x && a<x+w && b>=y && b<y+h;}
    bool overlaps(const Pad& p) const noexcept {
        return x<p.x+p.w && p.x<x+w && y<p.y+p.h && p.y<y+h;
    }
};
enum class Effect { Visibility, Clock, Step, Capture };
enum class Codec { Png, Jpeg, Bmp };
struct Shot {Codec codec{Codec::Png};int quality{95};bool cleanScene{};};
struct Rule {
    std::string owner,id;
    bool cameraActive{};
    Chord binding;
    std::optional<Pad> touch;
    Effect effect{};
    Mask hide{};
    std::string target;
    Shot shot{};
    std::string name() const {return owner+"/"+id;}
};
struct Plan {
    enum class Mode { Normal, Hold, One } mode{};
    bool operator==(const Plan&)const=default;
};

class Gates {
    struct Slot {
        Rule rule;
        bool active{};
        std::uint32_t steps{};
    };
    std::vector<Slot> slots_;
    Mask hidden_{};
    Slot* find(const std::string& owner,const std::string& id){
        for(auto& s:slots_)if(s.rule.owner==owner && s.rule.id==id)return &s;
        return nullptr;
    }
public:
    Gates()=default;
    explicit Gates(std::vector<Rule> rules){
        if(rules.size()>64)throw std::invalid_argument("too many frame controls");
        for(auto& r:rules){
            if(r.owner.empty() || r.id.empty() || r.binding.key.empty())
                throw std::invalid_argument("missing control identity or key");
            if(r.effect==Effect::Visibility && (!r.hide || (r.hide&~all)))
                throw std::invalid_argument("invalid visibility mask: "+r.name());
            for(const auto& s:slots_){
                const auto& other=s.rule;
                if(other.owner==r.owner && other.id==r.id)
                    throw std::invalid_argument("duplicate control: "+r.name());
                if(other.binding==r.binding)
                    throw std::invalid_argument("conflicting chord "+r.binding.text()+": "+other.name()+
                        " and "+r.name()+"; change one binding");
                if(other.touch && r.touch && other.touch->overlaps(*r.touch))
                    throw std::invalid_argument("overlapping touch controls: "+other.name()+" and "+r.name());
            }
            slots_.push_back({std::move(r),false,0});
        }
        for(const auto& s:slots_)if(s.rule.effect==Effect::Step){
            const auto* clock=find(s.rule.owner,s.rule.target);
            if(!clock || clock->rule.effect!=Effect::Clock)
                throw std::invalid_argument("step must target a clock in the same package: "+s.rule.name());
        }
    }
    void clear() noexcept {
        hidden_=0;
        for(auto& s:slots_){s.active=false;s.steps=0;}
    }
    std::size_t size() const noexcept{return slots_.size();}
    Mask hidden() const noexcept{return hidden_;}
    const Rule& rule(std::size_t i) const {return slots_.at(i).rule;}
    bool active(std::size_t i) const {return slots_.at(i).active;}
    bool visible(Layer layer) const noexcept {return !(hidden_&bit(layer));}
    bool paused() const noexcept {
        for(const auto& s:slots_)if(s.rule.effect==Effect::Clock && s.active)return true;
        return false;
    }
    std::optional<std::size_t> lookup(const Chord& binding) const noexcept {
        for(std::size_t i=0;i<size();++i)if(slots_[i].rule.binding==binding)return i;
        return {};
    }
    std::optional<std::size_t> hit(float x,float y) const noexcept {
        for(std::size_t i=0;i<size();++i)
            if(const auto& pad=slots_[i].rule.touch;pad && pad->hit(x,y))return i;
        return {};
    }
    void trigger(std::size_t i){
        auto& s=slots_.at(i);
        if(s.rule.effect==Effect::Capture)return;
        if(s.rule.effect==Effect::Step){
            auto& clock=*find(s.rule.owner,s.rule.target);
            if(clock.active && clock.steps<32)++clock.steps;
            return;
        }
        s.active=!s.active;
        s.steps=0;
        if(s.rule.effect==Effect::Visibility){
            hidden_=0;
            for(const auto& slot:slots_)
                if(slot.active && slot.rule.effect==Effect::Visibility)hidden_|=slot.rule.hide;
        }
    }
    // One owner cannot release another owner's pause. Only consume requests at
    // the real simulation boundary; never drain them behind a system pause.
    Plan next(bool canAdvance) noexcept {
        if(!paused())return {};
        if(!canAdvance)return {Plan::Mode::Hold};
        for(const auto& s:slots_)if(s.active && s.rule.effect==Effect::Clock && !s.steps)
            return {Plan::Mode::Hold};
        for(auto& s:slots_)if(s.active && s.rule.effect==Effect::Clock)--s.steps;
        return {Plan::Mode::One};
    }
};
Gates Mounted();
} // namespace pal4::mods::controls
