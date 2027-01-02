#pragma once
#include "settings_commit.h"
#include "launcher/core/render_scale.h"
#include "../../../game/app/sdl/render_preference_store.h"
#include <array>
#include <fstream>
#include <string>

namespace pal4::switch_game {
struct LauncherSettings {
    // Retain the first numeric field read by older player builds.
    bool performance{true}, fps{}, graph{}, debug{}, autoUpdate{true};
    bool operator==(const LauncherSettings&) const = default;
    static LauncherSettings Load(const std::filesystem::path& root) {
        std::ifstream in(ReadSettingsPath(root/"launcher-settings.txt"));
        LauncherSettings result;
        int mode{};
        if (!(in>>mode) || (mode!=0 && mode!=1)) return result;
        result.performance = mode==1;
        std::string tag;
        auto full=result;
        if (in>>tag && tag=="Switch1" && in>>full.fps>>full.graph>>full.debug>>full.autoUpdate)
            return full;
        return result;
    }
    void Save(const std::filesystem::path& root) const {
        const auto path=root/"launcher-settings.txt";
        auto temp=path;
        temp+=".tmp";
        std::ofstream out(temp,std::ios::trunc);
        out<<performance<<" Switch1 "<<fps<<' '<<graph<<' '<<debug<<' '<<autoUpdate<<'\n';
        out.close();
        if (!out) throw std::runtime_error("cannot write launcher settings");
        CommitSettings(temp,path);
    }
};

enum class Setting { Quality, Limit, Filter, Distance, Scale, Fps, Graph, Debug, Update, Count };
inline vulkan::RenderPreferences LoadLauncherRendering(const std::filesystem::path& root) {
    // Zero in a real PAL4Render1 file is an explicit opt-out, not an unset limit.
    return vulkan::LoadRenderPreferencesOr(root,{30,1,1});
}
struct SettingsModel {
    LauncherSettings local;
    vulkan::RenderPreferences render;

    static SettingsModel Load(const std::filesystem::path& root) {
        return {LauncherSettings::Load(root),LoadLauncherRendering(root)};
    }
    template<std::size_t N>
    static unsigned Next(const std::array<std::uint32_t,N>& levels,unsigned current,int direction) {
        auto i=std::find(levels.begin(),levels.end(),current)-levels.begin();
        return levels[(i+(direction<0?N-1:1))%N];
    }
    void Change(Setting setting,int direction,const std::filesystem::path& root) {
        auto proposed=*this;
        auto& l=proposed.local;
        auto& r=proposed.render;
        switch (setting) {
        case Setting::Quality: l.performance=!l.performance; break;
        case Setting::Limit: r.frameRateLimit=r.frameRateLimit==30?0:30; break;
        case Setting::Filter: r.anisotropy=Next(vulkan::AnisotropyLevels,r.anisotropy,direction); break;
        case Setting::Distance: r.renderDistance=Next(vulkan::RenderDistanceLevels,r.renderDistance,direction); break;
        case Setting::Scale: r.renderScalePercent=Next(pal4::RenderScaleLevels,r.renderScalePercent,direction); break;
        case Setting::Fps: l.fps=!l.fps; break;
        case Setting::Graph: l.graph=!l.graph; break;
        case Setting::Debug: l.debug=!l.debug; break;
        case Setting::Update: l.autoUpdate=!l.autoUpdate; break;
        case Setting::Count: return;
        }
        if (l!=local) l.Save(root);
        else vulkan::SaveRenderPreferences(root,r);
        *this=proposed;
    }
};
}
