#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string_view>

namespace pal4::sdl_game {
struct Q01ClimbObservation {
    std::array<float,3> position{};
    bool route_arrived{},controller_enabled{},script_idle{},action_active{},correct_scene{};
    bool runtime_failed{};
};

struct Q01ClimbSample {
    std::optional<std::array<float,2>> reverse_waypoint;
    bool send_space{},finished{},success{};
    const char* boundary{};
};

// This driver never starts a script or changes a position. The caller drives
// the waypoint through the same input path as its other walking diagnostics.
class TestQ01Climb {
    enum class Phase {approach,descend,reverse_approach,ascend,passed,failed};
    struct Geometry {
        const char* declaration;
        std::array<float,2> center,reverse;
        float radius,layer_boundary;
        std::array<float,3> lower,upper;
    };
    struct Leg {
        bool script_seen{},locked_seen{};
        std::optional<std::array<float,3>> start,landing,restored;
    };
    static constexpr std::array<Geometry,2> kClimbs{{
        {"void func1012()",{-2662.8845f,721.7838f},{-2710.f,805.f},107.f,-150.f,
          {-2697.f,-385.f,808.f},{-2627.f,-75.f,670.f}},
        {"void func1013()",{725.9365f,895.0364f},{746.f,940.f},60.f,-200.f,
          {756.f,-378.f,951.f},{664.f,-107.f,832.f}},
    }};

    unsigned gob_;
    bool descend_only_;
    Phase phase_{Phase::approach};
    std::uint32_t age_{},stable_{};
    const char* boundary_{};
    Leg down_,up_;

    const Geometry& Map() const noexcept {return kClimbs[gob_-1u];}
    static float Distance(const std::array<float,3>& position,const std::array<float,2>& target){
        return std::hypot(position[0]-target[0],position[2]-target[1]);
    }
    static bool NearLanding(const std::array<float,3>& p,const std::array<float,3>& expected){
        // Arena placement resolves Y onto the original floor.
        return Distance(p,{expected[0],expected[2]})<=4.f && std::abs(p[1]-expected[1])<=7.f;
    }
    Q01ClimbSample Finish(const char* boundary,bool success=false){
        phase_=success?Phase::passed:Phase::failed;
        boundary_=boundary;
        return {{},false,true,success,boundary_};
    }
    Q01ClimbSample Confirm(Phase next,Leg& leg,const Q01ClimbObservation& o){
        leg.start=o.position;
        phase_=next;
        age_=stable_=0;
        return {{},true};
    }
    Q01ClimbSample ObserveLeg(const Q01ClimbObservation& o,Leg& leg,
                              const std::array<float,3>& expected,bool ascending){
        leg.script_seen|=o.action_active;
        leg.locked_seen|=leg.script_seen && !o.controller_enabled;
        const bool right_layer=ascending?o.position[1]>Map().layer_boundary:o.position[1]<Map().layer_boundary;
        if(leg.script_seen && right_layer && NearLanding(o.position,expected) && !leg.landing)leg.landing=o.position;
        if(leg.landing && leg.locked_seen && o.controller_enabled && o.script_idle && !o.action_active){
            if(!NearLanding(o.position,expected))return Finish("climb_restored_at_wrong_position");
            leg.restored=o.position;
            if(ascending)return Finish("q01_two_layers_and_control_verified",true);
            if(descend_only_)return Finish("q01_descent_and_control_verified",true);
            phase_=Phase::reverse_approach;
            age_=stable_=0;
            return {Map().reverse};
        }
        if(++age_>900u)return Finish(ascending?"climb_ascent_incomplete":"climb_descent_incomplete");
        return {};
    }
    static void WritePoint(std::ostream& out,const std::optional<std::array<float,3>>& p){
        if(p)out<<'['<<(*p)[0]<<','<<(*p)[1]<<','<<(*p)[2]<<']';else out<<"null";
    }
    static void WriteLeg(std::ostream& out,const Leg& leg){
        out<<"{\"script_seen\":"<<(leg.script_seen?"true":"false")
           <<",\"locked_seen\":"<<(leg.locked_seen?"true":"false")<<",\"start\":";
        WritePoint(out,leg.start);out<<",\"landing\":";WritePoint(out,leg.landing);
        out<<",\"restored\":";WritePoint(out,leg.restored);out<<'}';
    }
public:
    explicit TestQ01Climb(unsigned gob,bool descend_only=false):gob_(gob),descend_only_(descend_only){
        if(gob<1u || gob>kClimbs.size())throw std::invalid_argument("Q01 climb requires GOB 1 or 2");
    }
    std::string_view Declaration() const noexcept {return Map().declaration;}
    bool DescentVerified() const noexcept {return down_.restored.has_value();}
    bool OnLowerLayer(float height) const noexcept {return height<Map().layer_boundary;}
    Q01ClimbSample Sample(const Q01ClimbObservation& o){
        if(phase_==Phase::passed || phase_==Phase::failed)
            return {{},false,true,phase_==Phase::passed,boundary_};
        if(o.runtime_failed)return Finish("climb_runtime_failure");
        if(!o.correct_scene){
            if(phase_!=Phase::approach || o.route_arrived)return Finish("climb_scene_changed");
            return {};
        }
        for(auto value:o.position)if(!std::isfinite(value))return Finish("climb_position_unavailable");
        if(phase_==Phase::descend)return ObserveLeg(o,down_,Map().lower,false);
        if(phase_==Phase::ascend)return ObserveLeg(o,up_,Map().upper,true);
        const bool idle=o.controller_enabled && o.script_idle && !o.action_active;
        if(phase_==Phase::approach){
            if(!o.route_arrived)return {};
            if(++age_>600u)return Finish("climb_initial_approach_incomplete");
            if(!idle){stable_=0;return {};}
            if(o.position[1]<=Map().layer_boundary || Distance(o.position,Map().center)>Map().radius)
                return Finish("climb_initial_position_outside_upper_range");
            if(++stable_>=3u)return Confirm(Phase::descend,down_,o);
            return {};
        }
        if(++age_>900u)return Finish("climb_reverse_approach_incomplete");
        if(!idle){stable_=0;return {};}
        if(o.position[1]>=Map().layer_boundary)return Finish("climb_reverse_not_on_lower_layer");
        // Both reverse waypoints are farther than the navigation radius from
        // their scripted landing, so reaching either requires movement.
        if(Distance(o.position,Map().reverse)>10.f){stable_=0;return {Map().reverse};}
        if(Distance(o.position,Map().center)>Map().radius)return Finish("climb_reverse_position_outside_range");
        if(++stable_>=3u)return Confirm(Phase::ascend,up_,o);
        return {};
    }
    void WriteReport(std::ostream& out) const {
        out<<"{\"gob\":"<<gob_<<",\"script\":"<<std::quoted(Declaration())
           <<",\"success\":"<<(phase_==Phase::passed?"true":"false")<<",\"boundary\":"
           <<std::quoted(boundary_?boundary_:"incomplete")<<",\"down\":";
        WriteLeg(out,down_);out<<",\"up\":";WriteLeg(out,up_);out<<"}\n";
    }
};
}
