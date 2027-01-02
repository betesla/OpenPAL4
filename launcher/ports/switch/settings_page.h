#pragma once
#include "screen.h"
#include "settings.h"

namespace pal4::switch_game {
class SettingsPage {
    static constexpr int count=static_cast<int>(Setting::Count);
    const std::filesystem::path root{"sdmc:/switch/pal4-vulkan"};
    SettingsModel model=SettingsModel::Load(root);
    int cursor{};
    bool error{};
    static constexpr int rowPitch=48;
    static_assert(139+rowPitch*count<=579); // Keep the last touch target above the help line.
    static HitBox Row(int i) { return {72,139+rowPitch*i,1136,rowPitch-5}; }
    void Change(int direction) {
        try {
            model.Change(static_cast<Setting>(cursor),direction,root);
            error=false;
        } catch (const std::exception&) { error=true; }
    }
public:
    bool AutoUpdate() const { return model.local.autoUpdate; }
    bool Performance() const { return model.local.performance; }
    void Open() { cursor=0; error=false; }
    bool Tap(switch_game::Tap point) {
        for (int i=0;i<count;++i) {
            if (!Contains(Row(i),point)) continue;
            cursor=i;
            Change(point.x<640?-1:1);
            return true;
        }
        return false;
    }
    void Input(int dx,int dy,bool confirm) {
        if (dy) cursor=(cursor+dy+count)%count;
        else if (dx || confirm) Change(dx?dx:1);
    }
    void Draw(Screen& s) const {
        const auto& l=model.local;
        const auto& r=model.render;
        constexpr std::array<const char*,count> labels{
            "画质预设","帧率上限","各向异性过滤","渲染距离","渲染缩放","显示帧率","帧率曲线","游戏内调试菜单","自动更新"};
        auto toggle=[](bool v){return v?"开启":"关闭";};
        const std::array<std::string,count> values{
            l.performance?"性能优先 · 关闭阴影":"原画质 · 开启阴影",
            r.frameRateLimit?std::to_string(r.frameRateLimit)+" FPS":"跟随系统",
            r.anisotropy==1?"关闭":std::to_string(r.anisotropy)+"×",
            std::to_string(r.renderDistance)+"×",
            std::to_string(r.renderScalePercent)+"%",
            toggle(l.fps),toggle(l.graph),toggle(l.debug),toggle(l.autoUpdate)};
        for (int i=0;i<count;++i) {
            const auto b=Row(i);
            const bool selected=cursor==i;
            s.box(b,selected?s.colors.primary:s.colors.panel,selected?s.colors.accent:s.colors.border);
            s.text(b.x+22,b.y+11,labels[i],22,selected?s.colors.onPrimary:s.colors.text);
            s.text(b.x+b.w-26-s.measure(values[i],22),b.y+11,values[i],22,selected?s.colors.onPrimary:s.colors.accent);
        }
        constexpr std::array<const char*,count> help{
            "关闭阴影可减轻负载，不会更改渲染缩放。","系统同步仍然生效，游戏实际帧率取决于场景负载。",
            "提高斜视纹理清晰度，实际倍率受设备限制。","距离越远，场景绘制开销越高。",
            "降低 3D 场景分辨率可减轻负载，界面保持原分辨率。默认 100%。",
            "以实际呈现的帧数计算，每半秒更新一次。","保留最近约 30 秒的帧率变化。",
            "进入场景后按下右摇杆或点按调试按钮。加钱和属性变化会写入后续存档。",
            "启动检查发现新版后自动更新；关闭后仍可手动检查。"};
        s.text(72,579,error?"保存失败，设置未更改。请检查 SD 卡。":help[cursor],20,error?s.colors.accent:s.colors.text,1136);
        s.text(72,646,"上下选择   左右 / A 调整   自动保存",22,s.colors.muted);
        s.button(Back,"B  返回");
    }
};
}
