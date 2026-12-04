#include "test_post_combat_route.h"
#include <stdexcept>
#include <sstream>
using namespace pal4::sdl_game;

static void Check(bool condition) {
    if (!condition) throw std::runtime_error("post-combat route contract failed");
}

static PostCombatRouteObservation scene() {
    PostCombatRouteObservation o;
    o.world="M01"; o.application_state=1; o.controller_enabled=true; o.script_idle=true;
    return o;
}
int main() {
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); route.Sample(o);
        o.application_state=3; o.combat_request_assigned=true; o.random_combat_request=true;
        auto s=route.Sample(o);
        Check(!s.finished && !s.success && s.input.x==0 && s.input.y==0 && !s.confirm_edge);
        Check(s.waypoint==0);
        o=scene(); s=route.Sample(o);
        Check(!s.finished && !s.success && s.input.y==1 && s.waypoint==0);
        o.world="Q01"; route.Sample(o); o.world="M01"; o.m01_func2004_active=true;
        Check(route.Sample(o).success);
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); o.x=100; o.z=100; o.yaw=0;
        auto s=route.Sample(o); Check(s.input.x==-1 && s.input.y==0 && s.waypoint==0);
        o.controller_enabled=false; s=route.Sample(o); Check(s.input.x==0 && s.input.y==0);
        o.dialog_visible=true;
        bool confirmed=false; for(int i=0;i<15;++i) confirmed |= route.Sample(o).confirm_edge;
        Check(confirmed);
        o.world="Q01"; route.Sample(o); o.world="M01"; o.m01_func2004_active=true;
        s=route.Sample(o); Check(s.finished && s.success);
    }
    {
        std::istringstream points("0 0\n"); TestPostCombatRoute route(points);
        auto o=scene(); auto s=route.Sample(o); Check(!s.finished);
        for(int i=0;i<601 && !s.finished;++i) s=route.Sample(o);
        Check(s.finished && !s.success && s.boundary=="waypoints_exhausted_without_q01");
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); o.controller_enabled=false; PostCombatRouteSample s;
        for(int i=0;i<6002 && !s.finished;++i) s=route.Sample(o);
        Check(s.finished && !s.success && s.boundary=="scene_or_control_wait_budget_reached");
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); PostCombatRouteSample s;
        for(int i=0;i<299;++i) s=route.Sample(o);
        Check(!s.finished);
        s=route.Sample(o);
        Check(s.finished && !s.success && s.boundary=="navigation_stalled");
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); PostCombatRouteSample s;
        for(int i=1;i<=600;++i){o.x=static_cast<float>(i)*0.02f;s=route.Sample(o);}
        Check(!s.finished && !s.success && s.boundary.empty());
    }
    {
        std::istringstream points("0 100\n0 200\n"); TestPostCombatRoute route(points);
        auto o=scene(); PostCombatRouteSample s;
        for(int i=0;i<200;++i)s=route.Sample(o);
        Check(s.waypoint==0);
        o.z=91.0f; s=route.Sample(o);
        Check(s.waypoint==1 && !s.finished);
        for(int i=0;i<200;++i)s=route.Sample(o);
        Check(!s.finished && !s.success);
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); PostCombatRouteSample s;
        for(int i=0;i<200;++i)s=route.Sample(o);
        o.dialog_visible=true;
        for(int i=0;i<400;++i)s=route.Sample(o);
        o.dialog_visible=false;
        for(int i=0;i<200;++i)s=route.Sample(o);
        Check(!s.finished && !s.success);
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); PostCombatRouteSample s;
        for(int i=0;i<200;++i)s=route.Sample(o);
        o.application_state=3; o.combat_request_assigned=true; o.random_combat_request=true;
        for(int i=0;i<400;++i)s=route.Sample(o);
        o=scene();
        for(int i=0;i<200;++i)s=route.Sample(o);
        Check(!s.finished && !s.success);
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); route.Sample(o); o.world="Q01"; route.Sample(o);
        o.world="M01"; route.Sample(o); o.application_state=3;
        o.combat_request_assigned=true; o.first_scripted_request=true;
        auto s=route.Sample(o); Check(s.finished && s.success);
    }
    {
        std::istringstream points("0 100\n"); TestPostCombatRoute route(points);
        auto o=scene(); o.m01_func2004_active=true;
        Check(!route.Sample(o).success);
        o.combat_request_assigned=true; Check(!route.Sample(o).success);
    }
}
