#include "launcher/ui/adaptive_home.h"
#include "launcher/ports/apple/launcher_navigation.h"
#include "launcher/core/import/background_save.h"
#include <cassert>
#include <chrono>

namespace ui = pal4::launcher::ui;
using namespace pal4::apple::navigation;
using S = ui::HomeSlot;

static void screen(int w,int h,bool resume,bool crash,bool update,bool desktop) {
    const auto layout=ui::layoutHome(w,h,resume,crash,update,desktop);
    assert(layout.viewport>90);
    assert((layout[S::RESUME].h>0)==resume);
    assert((layout[S::UPDATE].h>0)==update);
    assert((layout[S::EXIT].h>0)==desktop);
    assert((layout[S::CRASH].h>0)==crash);
    assert((layout[S::PLAY].y!=layout[S::SETTINGS].y)==bool(layout.arrangement));
    for (const auto& row:ui::homeRows) for(int i=0;i<row.count;++i) {
        S slot=row.slots[i];
        auto a=layout[slot];
        if(!a.h)continue;
        assert(a.w>0 && a.x>=0 && a.x+a.w<=w);
        assert(a.y>=(row.pinned?layout.viewport:0));
        assert(a.y+a.h<=(row.pinned?h:layout.content));
        if(slot!=S::TITLE && slot!=S::DISCLAIMER && slot!=S::STORAGE)assert(a.h>=44);
        for(const auto& other:ui::homeRows) if(row.pinned==other.pinned)
            for(int j=0;j<other.count;++j){
                auto b=layout[other.slots[j]];
                if(!b.h || other.slots[j]==slot)continue;
                assert(a.x+a.w<=b.x || b.x+b.w<=a.x || a.y+a.h<=b.y || b.y+b.h<=a.y);
            }
    }
    // All visible actions must be reachable with the same navigation as the UI.
    ui::HomeVisibility visible{crash,true,update,desktop,resume,bool(layout.arrangement)};
    std::array<bool,ActionCount> seen{};
    seen[Play]=true;
    for(int k=0;k<ActionCount;++k)for(int i=0;i<ActionCount;++i)if(seen[i]){
        seen[Target(i,1,0,visible)]=true;
        seen[Target(i,0,1,visible)]=true;
    }
    for(int i=0;i<ActionCount;++i)
        assert(seen[i]==!(i==Quit&&!desktop || i==SendReport&&!crash || i==Resume&&!resume || i==NewVersion&&!update));
}

static void probe() {
    namespace fs=std::filesystem;
    const auto root=fs::temp_directory_path()/("pal4-resume-check-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    using pal4::launcher::HasBackgroundSave;
    assert(!HasBackgroundSave(root));
    assert(fs::create_directory(root));
    fs::create_directories(root/".resume/save");
    const auto path=root/".resume/save/0.dat";
    std::string bytes(4+3+52+4,0);
    bytes[0]=3;
    bytes[4+3+52]=17;
    bytes+="GA_SERIALIZE_FLAG";
    auto valid=[&] {
        std::ofstream(path,std::ios::binary)<<bytes;
        return HasBackgroundSave(root);
    };
    assert(valid());
    bytes.back()='X';
    assert(!valid());
    bytes.resize(4);
    assert(!valid());
    bytes.assign(4,char(255));
    assert(!valid());
    fs::remove_all(root);
}

int main() {
    probe();
    for(auto [w,h]:{std::pair{320,548},{390,760},{568,280},{690,310},{940,540},{1120,780}})
        for(int mask=0;mask<16;++mask)
            screen(w,h,mask&1,mask&2,mask&4,mask&8);
}
