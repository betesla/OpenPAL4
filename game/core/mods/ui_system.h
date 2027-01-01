#pragma once
#include "core/mods/ui_feedback.h"
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::mods::ui {
struct Control {std::string id,text,handler;std::vector<std::string> bindings;float x{},y{},width{},height{};std::int32_t value{};};
struct Panel {std::string owner,id,title;bool modal{};std::vector<Control> controls;std::string scene;};
// Contexts are owned by the running chapter, never by a guest. Only panels
// opting into that owner's signed scene receive transient button captions.
struct ScenePan { bool active{};float yaw{},pitch{}; };
inline thread_local ScenePan scenePan;
using Captions=std::map<std::string,std::string>;
extern thread_local std::map<std::pair<std::string,std::string>,Captions> scenePanels;
inline const std::string* Label(const Panel& p,const Control& c){
    if(p.scene.empty())return &c.text;
    const auto panel=scenePanels.find({p.owner,p.scene});
    if(panel==scenePanels.end())return nullptr;
    const auto label=panel->second.find(c.id);
    return label==panel->second.end()?nullptr:label->second.empty()?&c.text:&label->second;
}
using Action=std::function<void(std::string_view,std::string_view,std::int32_t)>;
class System {
public:
    // Atomic replacement: malformed or conflicting declarations do not replace the live UI.
    void Load(const std::map<std::string,std::pair<std::string,std::string>>& resources);
    FeedbackTable LoadWithFeedback(const std::map<std::string,std::pair<std::string,std::string>>& resources);
    void SetVisible(bool visible);
    bool Visible() const noexcept{return visible_;}
    const std::vector<Panel>& Panels()const noexcept{return panels_;}
    int Focus()const noexcept{return focus_;}
    bool Pointer(float x,float y,bool down,bool up,const Action&);
    bool Navigate(int direction);
    bool Activate(bool down,bool up,const Action&);
    bool Shortcut(std::string_view binding,bool down,bool up,const Action&);
    bool Escape();
    void Cancel() noexcept;
private:
    std::vector<Panel> panels_;
    bool visible_{};int focus_{},pressed_{-1},shortcutPressed_{-1};
    std::vector<std::pair<std::size_t,std::size_t>> controls_;
};
}
