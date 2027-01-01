#pragma once

#include "app/mods/p0_bridge.h"
#include "core/mods/rule.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ostream>

namespace pal4::sdl_game {
// A service may request a *normal* Confirm. The controller, choice UI and
// player retain priority. Never call the guest from inside a native dialog hook.
class DialogueAdvancePolicy final {
    static constexpr std::string_view api_="pal4.rules.dialogue";
    struct Stage {
        std::uint64_t revision, generation, id;
        std::uint32_t page;
        bool finished;
        bool operator==(const Stage&) const=default;
    };
    Stage stage_{};
    double elapsed_{}, next_{};
    bool sent_{};
    static Stage Identify(const auto& page){
        return {mods::contentRevision,page.generation,page.id,page.page,page.finished};
    }
    void Reset(Stage stage){
        stage_=stage;
        elapsed_=next_=0;
        sent_=false;
    }
public:
    // Called once per presented frame; dt is foreground seconds, never a
    // multiplied simulation step. Cancel also on unmount, pause or manual input.
    template<class Host>
    bool Tick(Host& h,double dt,bool available){
        if(!available || !mods::rules::bound(api_) || !h.dialog || !h.dialog->Visible() ||
           !std::isfinite(dt) || dt<=0){
            Reset({});
            return false;
        }
        const auto page=h.dialog->PageStatus();
        if(!page.id){Reset({});return false;} // visible but no layout yet
        const auto stage=Identify(page);
        if(stage_!=stage)Reset(stage);
        if(sent_)return false;
        elapsed_=std::min(86400.,elapsed_+std::min(.15,dt));
        if(elapsed_<next_)return false;
        // At most 12.5 polls/sec during dialogue; none during free exploration.
        next_=elapsed_+.080;
        const bool playing=page.voice && h.sound_services && h.sound_services->SamplePlaying(page.voice);
        double confirm=0;
        if(!mods::rules::decide(api_,"advancePage",
                {{"page",page.page},{"length",page.length},{"finished",page.finished},
                 {"last",page.last},{"voiced",bool(page.voice)},{"speaking",playing},
                 {"elapsedMs",std::round(elapsed_*1000.)}},
                {{"confirm",confirm,0,1,true}}) || confirm!=1)return false;
        // A script can invoke other hooks. Do not apply an old receipt to a
        // fresh page or turn a reveal into a second (close) press.
        if(!h.dialog || !h.dialog->Visible() || Identify(h.dialog->PageStatus())!=stage)return false;
        sent_=true;
        if(std::getenv("PAL4_TRACE_PRESENTATION"))
            h.trace<<"presentation advance id="<<page.id<<" page="<<page.page
                   <<" finished="<<page.finished<<" last="<<page.last
                   <<" speaking="<<playing<<" ms="<<std::round(elapsed_*1000.)<<std::endl;
        return true;
    }
};
} // namespace pal4::sdl_game
