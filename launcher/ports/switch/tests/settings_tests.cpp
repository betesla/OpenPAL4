#include "../debug_state.h"
#include <chrono>
#include <cmath>
#include <iostream>

namespace {
using namespace pal4::switch_game;
namespace fs=std::filesystem;
void Check(bool pass,int line) {
    if (!pass) throw std::runtime_error("Switch settings contract failed at "+std::to_string(line));
}
#define VERIFY(x) Check((x),__LINE__)

void Settings(const fs::path& root) {
    auto model=SettingsModel::Load(root);
    VERIFY(model.render.frameRateLimit==30 && model.render.renderDistance==1);
    VERIFY(model.render.renderScalePercent==100);
    VERIFY(model.local.performance && model.local.autoUpdate);
    VERIFY(!model.local.debug && !model.local.fps && !model.local.graph);
    const auto file=root/"launcher-settings.txt";
    std::ofstream(file)<<"0\n";
    std::ofstream(root/"pal4-render.cfg")<<"PAL4Render1 60 4\n";
    model=SettingsModel::Load(root);
    VERIFY(!model.local.performance && model.local.autoUpdate);
    VERIFY(model.render.frameRateLimit==60 && model.render.anisotropy==4 && model.render.renderDistance==1);
    VERIFY(model.render.renderScalePercent==100); // Legacy PAL4Render1 without distance or scale.
    for (const auto item:{Setting::Fps,Setting::Graph,Setting::Debug,Setting::Update}) model.Change(item,1,root);
    VERIFY(!model.local.performance && !model.local.autoUpdate && model.local.fps && model.local.graph && model.local.debug);
    VERIFY(LauncherSettings::Load(root)==model.local);
    VERIFY(pal4::vulkan::LoadRenderPreferences(root)==model.render);
    model.Change(Setting::Limit,1,root);
    VERIFY(model.render.frameRateLimit==30);
    model.Change(Setting::Filter,-1,root);
    model.Change(Setting::Distance,-1,root);
    VERIFY(model.render.anisotropy==2 && model.render.renderDistance==8);
    VERIFY(pal4::vulkan::LoadRenderPreferences(root)==model.render);
    for (unsigned scale : {50u,67u,75u,85u,100u}) {
        model.Change(Setting::Scale,1,root);
        VERIFY(model.render.renderScalePercent==scale);
        VERIFY(model.render.frameRateLimit==30 && model.render.anisotropy==2 && model.render.renderDistance==8);
        VERIFY(LoadLauncherRendering(root)==model.render && LauncherSettings::Load(root)==model.local);
    }
    model.Change(Setting::Scale,-1,root);
    VERIFY(model.render.renderScalePercent==85);
    model.Change(Setting::Limit,1,root);
    model.Change(Setting::Distance,1,root);
    VERIFY(model.render.frameRateLimit==0 && model.render.renderDistance==1);
    VERIFY(SettingsModel::Load(root).render.frameRateLimit==0);
    VERIFY(SettingsModel::Load(root).render.renderScalePercent==85);
    VERIFY(pal4::vulkan::LoadRenderPreferences(root)==model.render);
    fs::rename(file,SettingsBackup(file)); // interrupted between the two SD moves
    VERIFY(LauncherSettings::Load(root)==model.local);
    model.Change(Setting::Quality,1,root);
    int legacy=-1;
    std::ifstream(file)>>legacy;
    VERIFY(legacy==1 && !fs::exists(SettingsBackup(file)));
    VERIFY(LoadLauncherRendering(root).renderScalePercent==85);
    bool scaleFailed=false;
    try { model.Change(Setting::Scale,-1,file); } // A file cannot serve as a settings directory.
    catch (const std::runtime_error&) { scaleFailed=true; }
    VERIFY(scaleFailed && model.render.renderScalePercent==85 && model.render==LoadLauncherRendering(root));
    const auto before=model.local;
    bool failed=false;
    try { CommitSettings(root/"missing-temp",file); }
    catch (const fs::filesystem_error&) { failed=true; }
    VERIFY(failed && LauncherSettings::Load(root)==before);
    failed=false;
    try { model.Change(Setting::Debug,1,root/"missing-directory"); }
    catch (const std::runtime_error&) { failed=true; }
    VERIFY(failed && model.local==before);
    std::ofstream(file)<<"0 Switch1 1 1 1 invalid";
    VERIFY(!LauncherSettings::Load(root).debug && LauncherSettings::Load(root).autoUpdate);
}
void Debug() {
    DebugMenu menu;
    menu.Activate();
    VERIFY(!menu.actions.Take().stats);
    menu.open=true;
    menu.Move(0,-1);
    VERIFY(menu.cursor==6);
    menu.Move(1,0);
    menu.Activate();
    VERIFY(!menu.open);
    menu.open=true;
    for (int i=0;i<7;++i) {menu.cursor=i;menu.Activate();}
    const auto actions=menu.actions.Take();
    VERIFY(actions.stats==7 && actions.money==1000 && actions.lock_health && actions.no_chase && actions.one_hit_kill);
    const auto sticky=menu.actions.Take();
    VERIFY(!sticky.stats && !sticky.money && sticky.lock_health && sticky.no_chase && sticky.one_hit_kill);
    for (int i=4;i<7;++i) {menu.cursor=i;menu.Activate();}
    const auto clear=menu.actions.Take();
    VERIFY(!clear.lock_health && !clear.no_chase && !clear.one_hit_kill);
    menu.cursor=3;
    menu.Activate();
    menu.Reset();
    VERIFY(!menu.open && !menu.actions.Take().money);
}
void Frames() {
    FrameRateHistory h;
    VERIFY(!h.Sample(UINT32_MAX-4,100));
    VERIFY(!h.Sample(5,599));
    VERIFY(h.Sample(10,600) && h.size==1 && std::abs(h.samples[0]-30.f)<.01f);
    for (unsigned i=1;i<=60;++i) VERIFY(h.Sample(10+30*i,600+500*i));
    VERIFY(h.size==60 && h.samples.front()==60.f && h.samples.back()==60.f);
    h.Reset();
    VERIFY(!h.Sample(1900,99999) && h.size==0);
}
}
int main() {
    try {
        const auto dir=fs::temp_directory_path()/("pal4-switch-settings-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(dir)) throw std::runtime_error("unable to create isolated test directory");
        struct Cleanup {
            fs::path root;
            ~Cleanup() { std::error_code ignored; fs::remove_all(root,ignored); }
        } cleanup{dir};
        Settings(dir);
        Debug();
        Frames();
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
