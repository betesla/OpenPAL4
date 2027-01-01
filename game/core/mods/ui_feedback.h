#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace pal4::mods::ui {
// Transient UI only: no save state, no retained pointers into a mounted panel.
struct Meter {
    std::string title,unit,marker,empty;
    std::uint32_t maximum{},segments{},durationMs{},fadeMs{};
    std::uint32_t Count(std::uint32_t value) const noexcept {
        if(!maximum || !value)return 0;
        return static_cast<std::uint32_t>((std::uint64_t(std::min(value,maximum))*segments+maximum-1)/maximum);
    }
    float Opacity(std::uint64_t elapsed) const noexcept {
        if(elapsed>=durationMs)return 0;
        const auto remaining=durationMs-elapsed;
        return remaining>=fadeMs ? 1.f : float(remaining)/float(fadeMs);
    }
};
using FeedbackTable=std::map<std::pair<std::string,std::string>,Meter>;
struct Reading {std::string text;float opacity;};
class Feedback {
    FeedbackTable definitions_;
    std::optional<Meter> meter_;
    std::uint64_t start_{};
    std::int32_t value_{};
public:
    void Reset(FeedbackTable definitions={}){
        definitions_=std::move(definitions);
        meter_.reset();
    }
    void Commit(std::string_view owner,std::string_view action,std::int32_t result,std::uint64_t now){
        if(definitions_.empty())return;
        const auto i=definitions_.find({std::string(owner),std::string(action)});
        if(i==definitions_.end() || result<0 || std::uint32_t(result)>i->second.maximum)return;
        meter_=i->second;
        start_=now;
        value_=result;
    }
    std::optional<Reading> At(std::uint64_t now) const {
        if(!meter_)return {};
        const auto& m=*meter_;
        const auto opacity=m.Opacity(now<start_?0:now-start_);
        if(opacity<=0)return {};
        std::string text=m.title+" "+std::to_string(value_)+m.unit;
        if(m.segments){
            text+=' ';
            if(!value_)text+=m.empty;
            for(auto n=m.Count(std::uint32_t(value_));n;--n)text+=m.marker;
        }
        return Reading{std::move(text),opacity};
    }
};

// Single printable US keycaps in SDL keycode order. No locale-sensitive
// aliases, ambiguous key names or bindings for reserved navigation buttons.
inline bool IsPressKey(std::string_view key) noexcept {
    return (key.size()==1 && std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789[]-=\x60,./;'\\").find(key.front())!=std::string_view::npos)
        || (key.size()==2 && key[0]=='F' && key[1]>='1' && key[1]<='9')
        || key=="F10" || key=="F11" || key=="F12";
}
} // namespace pal4::mods::ui
