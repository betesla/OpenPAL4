#pragma once
#include "mainline_input_plan.h"
#include <algorithm>
#include <array>
#include <map>
#include <cmath>
#include <iterator>
#include <istream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace pal4::graphics::test {
// Test-driver steering only. Reads observed position/yaw and emits the same
// bounded direction buttons as a player; never writes position or calls CSBs.
class MainlineWaypointInput {
    std::vector<std::array<float,2>> points_;
    std::size_t next_{};
public:
    explicit MainlineWaypointInput(std::istream& source){
        std::string line;
        while(std::getline(source,line)){
            if(const auto comment=line.find('#');comment!=std::string::npos)line.resize(comment);
            std::istringstream row(line);row>>std::ws;if(row.eof())continue;
            std::array<float,2> p{};std::string trailing;
            if(!(row>>p[0]>>p[1])||row>>trailing||!std::isfinite(p[0])||!std::isfinite(p[1])||
               std::abs(p[0])>100000||std::abs(p[1])>100000||points_.size()>=64)
                throw std::invalid_argument("invalid or unbounded diagnostic waypoint");
            points_.push_back(p);
        }
        if(!source.eof()||points_.empty())throw std::invalid_argument("empty or unreadable diagnostic waypoints");
    }
    std::size_t Next()const{return next_;}
    bool Finished()const{return next_==points_.size();}
    MainlineInput Sample(float x,float z,float yaw){
        if(!std::isfinite(x)||!std::isfinite(z)||!std::isfinite(yaw))
            throw std::invalid_argument("nonfinite observed navigation state");
        while(!Finished()&&std::hypot(points_[next_][0]-x,points_[next_][1]-z)<10.f)++next_;
        if(Finished())return {};
        const float heading=std::atan2(points_[next_][0]-x,points_[next_][1]-z)*180.f/3.14159265358979323846f;
        const float error=std::remainder(heading-yaw,360.f);
        return std::abs(error)>2.5f?MainlineInput{error>0?1.f:-1.f,0,false}:MainlineInput{0,1,false};
    }
    // Invert the exact horizontal basis used by PlanModernGamepad:
    // world direction = forward * iy - right * ix. The normalized
    // joystick vector still goes through the real movement/turning code.
    MainlineInput SampleCamera(float x,float z,const std::array<float,3>& right,const std::array<float,3>& forward){
        if(!std::isfinite(x)||!std::isfinite(z)||!std::isfinite(right[0])||!std::isfinite(right[2])||
           !std::isfinite(forward[0])||!std::isfinite(forward[2]))
            throw std::invalid_argument("nonfinite camera navigation state");
        while(!Finished()&&std::hypot(points_[next_][0]-x,points_[next_][1]-z)<10.f)++next_;
        if(Finished())return {};
        const float dx=points_[next_][0]-x,dz=points_[next_][1]-z;
        const float determinant=forward[0]*right[2]-right[0]*forward[2];
        if(std::abs(determinant)<1e-5f)throw std::invalid_argument("degenerate camera navigation basis");
        float ix=(dx*forward[2]-forward[0]*dz)/determinant;
        float iy=(right[2]*dx-right[0]*dz)/determinant;
        const float magnitude=std::max(std::abs(ix),std::abs(iy));
        if(!std::isfinite(magnitude)||magnitude<=0.f)throw std::invalid_argument("invalid camera navigation vector");
        return {ix/magnitude,iy/magnitude,false};
    }
};

// Scene names are labels for diagnostic button segments; they never select or
// load a scene. An optional -2 through -8 suffix selects a later visit.
// Each label carries at most 128 ordinary-input X/Z hints.
class MainlineSceneWaypointInput {
    struct Route {
        std::vector<std::array<float,2>> points;
        std::size_t next{};
    };
    std::map<std::string,Route,std::less<>> routes_;
public:
    explicit MainlineSceneWaypointInput(std::istream& source){
        std::string line,current;
        while(std::getline(source,line)){
            if(const auto comment=line.find('#');comment!=std::string::npos)line.resize(comment);
            std::istringstream row(line);row>>std::ws;if(row.eof())continue;
            std::string first;row>>first;
            if(first=="scene"){
                std::string trailing;
                if(!(row>>current)||row>>trailing||routes_.contains(current)||routes_.size()>=8)
                    throw std::invalid_argument("invalid, duplicate, or excessive diagnostic scene route");
                const std::string_view label=current;
                const auto separator=label.find('-');
                const auto scene=label.substr(0,separator);
                if(scene.empty() || scene.size()>8 ||
                   !std::all_of(scene.begin(),scene.end(),[](char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9');}) ||
                   (separator!=std::string_view::npos &&
                    (label.size()!=separator+2 || label.back()<'2' || label.back()>'8')))
                    throw std::invalid_argument("invalid diagnostic scene label");
                routes_.try_emplace(current);
                continue;
            }
            if(current.empty())throw std::invalid_argument("scene route waypoint precedes its scene label");
            std::istringstream point(first+' '+std::string(std::istreambuf_iterator<char>(row),{}));
            std::array<float,2> p{};std::string trailing;
            auto& route=routes_.at(current);
            if(!(point>>p[0]>>p[1])||point>>trailing||!std::isfinite(p[0])||!std::isfinite(p[1])||
               std::abs(p[0])>100000||std::abs(p[1])>100000||route.points.size()>=128)
                throw std::invalid_argument("invalid or unbounded scene waypoint");
            route.points.push_back(p);
        }
        if(!source.eof()||routes_.empty()||std::any_of(routes_.begin(),routes_.end(),[](const auto& entry){return entry.second.points.empty();}))
            throw std::invalid_argument("empty or unreadable diagnostic scene routes");
    }
    std::optional<MainlineInput> Sample(std::string_view scene,float x,float z,float yaw){
        const auto it=routes_.find(scene);if(it==routes_.end())return {};
        auto& route=it->second;
        if(!std::isfinite(x)||!std::isfinite(z)||!std::isfinite(yaw))
            throw std::invalid_argument("nonfinite observed navigation state");
        while(route.next<route.points.size()&&std::hypot(route.points[route.next][0]-x,route.points[route.next][1]-z)<10.f)++route.next;
        if(route.next==route.points.size())return MainlineInput{};
        const float heading=std::atan2(route.points[route.next][0]-x,route.points[route.next][1]-z)*180.f/3.14159265358979323846f;
        const float error=std::remainder(heading-yaw,360.f);
        return std::abs(error)>2.5f?MainlineInput{error>0?1.f:-1.f,0,false}:MainlineInput{0,1,false};
    }
    // Select real camera-relative direction buttons; does not write player or camera state.
    std::optional<MainlineInput> SampleCamera(std::string_view scene,float x,float z,
        const std::array<float,3>& right,const std::array<float,3>& forward){
        const auto it=routes_.find(scene);if(it==routes_.end())return {};
        auto& route=it->second;
        while(route.next<route.points.size()&&std::hypot(route.points[route.next][0]-x,route.points[route.next][1]-z)<10.f)++route.next;
        if(route.next==route.points.size())return MainlineInput{};
        const float dx=route.points[route.next][0]-x,dz=route.points[route.next][1]-z;
        if(!std::isfinite(dx)||!std::isfinite(dz)||!std::isfinite(right[0])||!std::isfinite(right[2])||
           !std::isfinite(forward[0])||!std::isfinite(forward[2]))throw std::invalid_argument("nonfinite camera navigation state");
        float best=-2.f;MainlineInput result{};
        for(int iy=-1;iy<=1;++iy)for(int ix=-1;ix<=1;++ix){
            if(!ix&&!iy)continue;
            const float vx=ix*right[0]+iy*forward[0],vz=ix*right[2]+iy*forward[2];
            const float length=std::hypot(vx,vz);if(length<1e-5f)continue;
            const float score=(dx*vx+dz*vz)/(std::hypot(dx,dz)*length);
            if(score>best){best=score;result={float(ix),float(iy),false};}
        }
        if(best < -1.f)throw std::invalid_argument("degenerate camera navigation basis");
        return result;
    }
    std::size_t Next(std::string_view scene)const{const auto it=routes_.find(scene);return it==routes_.end()?0:it->second.next;}
    bool Finished(std::string_view scene)const{const auto it=routes_.find(scene);return it!=routes_.end()&&it->second.next==it->second.points.size();}
    bool Contains(std::string_view scene)const{return routes_.contains(scene);}
};
}
