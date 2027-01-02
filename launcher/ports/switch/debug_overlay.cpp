#include "debug_overlay.h"
#include "app/sdl/sdl_gamepad.h"
#include "ports/switch/tap.h"
#include "ports/switch/vulkan_host.h"
#include "ui/rmlui/host/context_geometry.h"
#include <RmlUi/Core.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <switch.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <utility>

namespace pal4::switch_game {
namespace {
constexpr char name[]="pal4-switch-overlay";
struct Box {
    int x,y,w,h;
    bool Contains(int px,int py) const { return x<=px && px<x+w && y<=py && py<y+h; }
};
constexpr Box tab{1172,330,96,54};
constexpr Box item(int i) {return {804+228*(i%2),256+64*(i/2),220,56};}
}

// Do not re-render the game's context: translucent combat/HUD elements would
// be composited twice. The optional overlay owns only its own small document.
struct DebugOverlay::Impl {
    LauncherSettings options;
    DebugMenu menu;
    FrameRateHistory history;
    Rml::Context* context{};
    Rml::ElementDocument* document{};
    Rml::Geometry graph;
    bool playable{},pressed{},stick{},drain{},direction{},dirty{true};
    int width{},height{};
    AppletHookCookie cookie{};
    std::atomic<bool> resumed{};
    explicit Impl(LauncherSettings settings):options(settings) {
        context=Rml::CreateContext(name,{touchWidth,touchHeight});
        if (!context) throw std::runtime_error("Switch overlay context unavailable");
        try {
            document=context->LoadDocumentFromMemory(R"(<rml><head><style>
                body {font-family:pal4-system;color:#f4f7fa;}
                div {position:absolute;box-sizing:border-box;background-color:#102132eb;
                     border-radius:7px;text-align:center;}
                .on {background-color:#14655a;}
                .selected {color:#ffdf93;border:2px #ffcc64;}
            </style></head><body></body></rml>)");
            if (!document) throw std::runtime_error("Switch overlay document unavailable");
            document->Show();
        } catch (...) { Rml::RemoveContext(name); throw; }
        appletHook(&cookie,[](AppletHookType type,void* data) {
            if (type==AppletHookType_OnResume || type==AppletHookType_OnFocusState)
                static_cast<Impl*>(data)->resumed.store(true);
        },this);
    }
    ~Impl() {
        appletUnhook(&cookie);
        graph={};
        Rml::RemoveContext(name);
    }
    void Build() {
        std::string html;
        auto px=[&](int v){return std::to_string(v*height/touchHeight)+"px;";};
        auto add=[&](Box b,const char* label,bool on=false,bool selected=false) {
            html+="<div class='"+std::string(on?"on ":"")+(selected?"selected":"")+
                "' style='left:"+px(b.x)+"top:"+px(b.y)+"width:"+px(b.w)+"height:"+px(b.h)+
                "line-height:"+px(b.h-(selected?4:0))+"font-size:"+px(22)+"'>"+label+"</div>";
        };
        if (options.fps) {
            char label[40]="— FPS";
            if (history.size) std::snprintf(label,sizeof(label),"%.1f FPS",history.samples[history.size-1]);
            add({290,10,134,36},label);
        }
        if (playable && !menu.open) add(tab,"调试",menu.lock||menu.chase||menu.lethal);
        if (playable && menu.open) {
            add({798,194,462,54},"调试   方向键选择 · A 使用 · B 收起");
            const char* titles[]{"精 +100","气 +100","神 +100","金钱 +1000",
                menu.lock?"锁血 100 · 开":"锁血 100 · 关", menu.chase?"不追击 · 开":"不追击 · 关",
                menu.lethal?"一击毙命 · 开":"一击毙命 · 关","收起"};
            for (int i=0;i<DebugMenu::count;++i)
                add(item(i),titles[i],(i==4&&menu.lock)||(i==5&&menu.chase)||(i==6&&menu.lethal),i==menu.cursor);
        }
        document->SetInnerRML(html);
        context->Update();
        dirty=false;
    }
    void BuildGraph() {
        Rml::Mesh mesh;
        const float scale=float(height)/touchHeight;
        const float top=options.fps?50.f:10.f;
        auto rect=[&](float x,float y,float w,float h,Rml::ColourbPremultiplied colour) {
            Rml::MeshUtilities::GenerateQuad(mesh,{scale*x,scale*y},{scale*w,scale*h},colour);
        };
        rect(290,top,190,68,{15,31,47,210});
        rect(295,top+34,180,1,{98,139,150,255});
        for (unsigned i=0;i<history.size;++i) {
            const auto h=std::clamp(history.samples[i],1.f,60.f);
            rect(295+3.f*(60-history.size+i),top+64-h,2.5f,h,{106,225,198,255});
        }
        graph=context->GetRenderManager().MakeGeometry(std::move(mesh));
    }
    void Draw(vulkan::Host& host,int w,int h,bool active,bool feedback) {
        if (feedback || w<=0 || h<=0 || appletGetFocusState()!=AppletFocusState_InFocus) {
            playable=menu.open=false;
            history.Reset();
            dirty=true;
            return;
        }
        const bool resized=w!=width || h!=height;
        const bool reset=resumed.exchange(false);
        if (reset) history.Reset();
        if (resized) {
            context->SetDimensions({w,h});
            width=w; height=h;
        }
        active=active && options.debug;
        dirty|=resized || reset || active!=playable;
        playable=active;
        if (!active) menu.open=false;
        if (options.fps || options.graph) {
            using namespace std::chrono;
            const auto now=duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
            const auto count=static_cast<VulkanHost&>(host).PresentedFrames();
            const bool sampled=history.Sample(count,now);
            dirty|=sampled && options.fps;
            if (options.graph && (sampled || reset || resized || !graph || (!history.size && dirty))) BuildGraph();
        } else if (!playable) return;
        if (dirty) Build();
        if (playable || options.fps) rmlui::RenderUiContext(*context);
        if (options.graph && graph) {
            auto& manager=context->GetRenderManager();
            manager.PrepareRender({width,height});
            struct Reset { Rml::RenderManager& m; ~Reset(){m.ResetState();} } guard{manager};
            graph.Render({});
        }
    }
};

DebugOverlay::DebugOverlay(LauncherSettings options) {
    if (options.debug || options.graph || options.fps) impl=std::make_unique<Impl>(options);
}
DebugOverlay::~DebugOverlay()=default;
void DebugOverlay::Draw(vulkan::Host& host,int width,int height,bool playable,bool feedback) {
    if (impl) impl->Draw(host,width,height,playable,feedback);
}
bool DebugOverlay::Handle(const SDL_Event& e) {
    if (!impl || !impl->playable || (e.type!=SDL_MOUSEBUTTONDOWN && e.type!=SDL_MOUSEBUTTONUP)
        || e.button.which!=SDL_TOUCH_MOUSEID || e.button.button!=SDL_BUTTON_LEFT) return false;
    auto& p=*impl;
    const int x=e.button.x,y=e.button.y;
    // TapEvents delivers a down/up pair after release. Consume both halves.
    if (e.type==SDL_MOUSEBUTTONDOWN) {
        p.pressed=p.menu.open || tab.Contains(x,y);
        return p.pressed;
    }
    if (!std::exchange(p.pressed,false)) return false;
    if (!p.menu.open) p.menu.open=true;
    else {
        for (int i=0;i<DebugMenu::count;++i) if (item(i).Contains(x,y)) {
            p.menu.cursor=i;
            p.menu.Activate();
            break;
        }
    }
    p.dirty=true;
    return true;
}
void DebugOverlay::Filter(const sdl_game::Controller& controller,sdl_game::SemanticGamepadFrame& pad) {
    if (!impl || !impl->options.debug) return;
    auto& p=*impl;
    const bool stick=controller.Mapped() && controller.Button(SDL_CONTROLLER_BUTTON_RIGHTSTICK,0);
    const bool toggle=!std::exchange(p.stick,stick) && stick && p.playable;
    const int dx=pad.MenuHorizontal(pad.x),dy=pad.MenuVertical(pad.y);
    const bool move=!std::exchange(p.direction,bool(dx||dy)) && (dx||dy);
    if (toggle || (p.menu.open && pad.cancel.pressed)) {
        p.menu.open=!p.menu.open;
        p.dirty=true;
    } else if (p.menu.open && (move || pad.confirm.pressed)) {
        if (move) p.menu.Move(dx,dy);
        else p.menu.Activate();
        p.dirty=true;
    } else if (!p.menu.open && !p.drain) return;
    p.drain=pad.confirm.held || pad.cancel.held || pad.secondary.held || dx || dy;
    pad={};
}
bool DebugOverlay::DebugEnabled() const { return impl && impl->options.debug; }
portable::PartyDebugActions DebugOverlay::Take() { return impl->menu.actions.Take(); }
void DebugOverlay::Reset() { if (impl) {impl->menu.Reset();impl->dirty=true;} }
}
