#pragma once
// Test the real transport, even when the external guest deliberately conceals an error.
#include "app/mods/frame_bridge.h"
#include "core/mods/frame_values.h"
#include "core/effects/effect_render_state.h"
#include "core/combat/combat_view_action.h"
#include "core/scene/scene.h"
#include "core/scene/world.h"
#include <array>
#include <stdexcept>

namespace semantic_frame_checks {
using Json = nlohmann::json;
enum class Case { fx, fxEdit, fxKeep, fxHidden, fxFuture, fxCancel, fxAbort, fxExtra, fxPartial,
                  fxHandle, fxFloat, fxLow, fxHigh, fxCull, fxBool, fxWrongFlag, fxInvalidAfter, fxMalformed,
                  focus, focusAfter, focusKeep, focusHidden, focusInvalid, focusEmpty,
                  focusWrongStage, focusNoTarget, focusNegative, focusLarge, focusBool, focusFraction,
                  focusExtra, focusMissing, focusReject, focusRollback, focusFuture, focusBadAfter, rgba, rgbaAfter, rgbaCancel, rgbaLow, rgbaHigh, rgbaFraction, rgbaBoolean, rgbaShape,
                  rgbaExtra, rgbaArg, rgbaBadAfter, rgbaMissing, vector, affine, roundTrip, singular, badScale, outOfRange, partialMatrix, editInput, unsafeFlags, cancelMatrix,
                  text, byteText, nullText, blankText, undoText, sameText, badText, invalidBytes, writeTextArg, empty, keepOwner, undoEmpty, badOwner, valid, wrongSource, partial, silent, after,
                  draw, badColor, badCount, badLength, hit, badTriangle, badHeight, hitNull };
inline thread_local Case mode{};
inline thread_local bool checked{};
inline bool receive(const char*, Pal4FrameV2& api) noexcept {
    try {
        auto send = [&](const Json& request) {
            auto bytes = request.dump();
            std::size_t length{};
            return api.request(api.context, bytes.data(), bytes.size(), &length) != nullptr;
        };
        const Json good = {{"op", "return"}, {"value", {{"fromArg", 1}}}};
        switch (mode) {
        case Case::fx: case Case::fxEdit: case Case::fxKeep: case Case::fxHidden:
        case Case::fxFuture: case Case::fxCancel: case Case::fxAbort:
        case Case::fxExtra: case Case::fxPartial: case Case::fxHandle: case Case::fxFloat:
        case Case::fxLow: case Case::fxHigh: case Case::fxCull: case Case::fxBool:
        case Case::fxWrongFlag: case Case::fxInvalidAfter: case Case::fxMalformed: {
            if(mode==Case::fxHidden){
                checked=!send({{"op","self"}}) && !send({{"op","get"},{"index",0}});
                return true;
            }
            const auto result=[&](const Json& expected) {
                const auto q=Json{{"op","result"}}.dump();
                std::size_t length{};
                const auto* data=api.request(api.context,q.data(),q.size(),&length);
                return data && Json::parse(data,data+length)==expected;
            };
            const Json prior={{"source",4},{"destination",5},{"blend",true},{"depthTest",true},
                              {"depthWrite",false},{"cull",1},{"particle","none"}};
            if(mode==Case::fxFuture || mode==Case::fxMalformed){
                checked=send({{"op","original"}}) && !send({{"op","result"}}) &&
                        !send({{"op","return"},{"value",prior}});
                return true;
            }
            if(mode==Case::fxEdit || mode==Case::fxKeep || mode==Case::fxAbort || mode==Case::fxInvalidAfter)
                if(!send({{"op","original"}}) || !result(prior))return false;
            Json value={{"source",0},{"destination",9},{"blend",false},{"depthTest",false},
                        {"depthWrite",true},{"cull",3},{"particle","none"}};
            if(mode==Case::fxKeep)value=prior;
            if(mode==Case::fxExtra)value["scene_depth"]=1;
            if(mode==Case::fxPartial)value.erase("depthWrite");
            if(mode==Case::fxHandle)value["particle"]=42;
            if(mode==Case::fxInvalidAfter)value["particle"]="depth";
            if(mode==Case::fxFloat)value["source"]=1.5;
            if(mode==Case::fxLow)value["source"]=-1;
            if(mode==Case::fxHigh)value["destination"]=10;
            if(mode==Case::fxCull)value["cull"]=0;
            if(mode==Case::fxBool)value["cull"]=true;
            if(mode==Case::fxWrongFlag)value["blend"]=1;
            const bool wrote=send({{"op","return"},{"value",value}});
            const bool valid=mode==Case::fx || mode==Case::fxEdit || mode==Case::fxKeep ||
                             mode==Case::fxCancel || mode==Case::fxAbort;
            checked=valid ? wrote && result(value) : !wrote;
            return mode!=Case::fxCancel && mode!=Case::fxAbort;
        }
        case Case::focus: case Case::focusAfter: case Case::focusKeep:
        case Case::focusHidden: case Case::focusInvalid: case Case::focusEmpty:
        case Case::focusWrongStage: case Case::focusNoTarget: case Case::focusNegative:
        case Case::focusLarge: case Case::focusBool: case Case::focusFraction:
        case Case::focusExtra: case Case::focusMissing: case Case::focusReject:
        case Case::focusRollback: case Case::focusFuture: case Case::focusBadAfter: {
            if(mode==Case::focusHidden){
                checked=!send({{"op","self"}}) && !send({{"op","get"},{"index",0}});
                return true;
            }
            auto readAction=[&](const Json& expected) {
                const auto q=Json{{"op","result"}}.dump();
                std::size_t length{};
                const auto* data=api.request(api.context,q.data(),q.size(),&length);
                return data && Json::parse(data,data+length)==expected;
            };
            const Json prior={{"kind","magic"},{"stage","perform"},{"target",42}};
            if(mode==Case::focusFuture){
                checked=send({{"op","original"}}) && !send({{"op","result"}});
                return true;
            }
            if(mode==Case::focusAfter || mode==Case::focusRollback || mode==Case::focusKeep ||
               mode==Case::focusBadAfter){
                if(!send({{"op","original"}}) || !readAction(prior))return false;
            }
            Json value={{"kind","stunt"},{"stage","return"},{"target",91}};
            if(mode==Case::focusKeep)value=prior;
            if(mode==Case::focusEmpty)value=Json{{"kind",""},{"stage",""},{"target",0}};
            if(mode==Case::focusInvalid)value["kind"]="not-an-action";
            if(mode==Case::focusBadAfter || mode==Case::focusWrongStage)value["stage"]="protect";
            if(mode==Case::focusNoTarget)value=Json{{"kind","flee"},{"stage","perform"},{"target",1}};
            if(mode==Case::focusNegative)value["target"]=-1;
            if(mode==Case::focusLarge)value["target"]=4294967296ULL;
            if(mode==Case::focusBool)value["target"]=true;
            if(mode==Case::focusFraction)value["target"]=1.5;
            if(mode==Case::focusExtra)value["task"]=1;
            if(mode==Case::focusMissing)value.erase("stage");
            const bool wrote=send({{"op","return"},{"value",value}});
            const bool valid=mode==Case::focus || mode==Case::focusAfter || mode==Case::focusEmpty ||
                             mode==Case::focusKeep || mode==Case::focusReject || mode==Case::focusRollback;
            checked=valid ? wrote && readAction(value) : !wrote;
            return mode!=Case::focusReject && mode!=Case::focusRollback;
        }

        case Case::rgba: case Case::rgbaAfter: case Case::rgbaCancel:
        case Case::rgbaLow: case Case::rgbaHigh: case Case::rgbaFraction:
        case Case::rgbaBoolean: case Case::rgbaShape: case Case::rgbaExtra:
        case Case::rgbaArg: case Case::rgbaBadAfter: case Case::rgbaMissing: {
            if(mode==Case::rgbaMissing){checked=true;return true;}
            if(mode==Case::rgbaArg){
                checked=!send({{"op","get"},{"index",0}});
                return true;
            }
            auto readColor=[&](const Json& expected) {
                const auto q=Json{{"op","result"}}.dump();
                std::size_t length{};
                const auto* data=api.request(api.context,q.data(),q.size(),&length);
                return data && Json::parse(data,data+length)==expected;
            };
            if(mode==Case::rgbaAfter || mode==Case::rgbaCancel || mode==Case::rgbaBadAfter){
                if(!send({{"op","original"}}) || !readColor(Json::array({1,2,3,4})))return false;
            }
            Json value=Json::array({0,255,32,128});
            if(mode==Case::rgbaLow)value[2]=-1;
            if(mode==Case::rgbaHigh || mode==Case::rgbaBadAfter)value[3]=256;
            if(mode==Case::rgbaFraction)value[1]=0.75;
            if(mode==Case::rgbaBoolean)value[0]=true;
            if(mode==Case::rgbaShape)value=Json::array({2,3,4});
            if(mode==Case::rgbaExtra)value.push_back(1);
            const bool wrote=send({{"op","return"},{"value",value}});
            const bool valid=mode==Case::rgba || mode==Case::rgbaAfter || mode==Case::rgbaCancel;
            checked=valid ? wrote && readColor(value) : !wrote;
            return mode!=Case::rgbaCancel; // guest may hide a rejected partial write
        }
        case Case::vector:
            checked=send({{"op","return"},{"value",{3,2,-1}}});
            break;
        case Case::affine: case Case::roundTrip: case Case::singular:
        case Case::outOfRange: case Case::partialMatrix: case Case::badScale:
        case Case::editInput: case Case::unsafeFlags: case Case::cancelMatrix: {
            Json rows=Json::array({Json::array({2,0,0}),Json::array({0,1,0}),
                                   Json::array({0,0,-1}),Json::array({10,20,30})});
            if(mode==Case::editInput) {
                checked=!send({{"op","set"},{"index",0},{"value",777}});
                return true;
            }
            if(mode==Case::roundTrip || mode==Case::cancelMatrix || mode==Case::partialMatrix) {
                if(!send({{"op","original"}}))return false;
                const auto query=Json{{"op","result"}}.dump();
                std::size_t n{};
                const auto* data=api.request(api.context,query.data(),query.size(),&n);
                if(!data)return false;
                auto value=Json::parse(data,data+n);
                if(value.size()!=4 || value.at(3).at(0)!=55)return false;
                if(mode==Case::roundTrip)rows=value;
            }
            if(mode==Case::singular)rows[1]=rows[0];
            if(mode==Case::outOfRange)rows[3][2]=1.e8;
            if(mode==Case::badScale)rows[1][1]=1.e-8;
            if(mode==Case::unsafeFlags)rows.push_back(3);
            if(mode==Case::partialMatrix)rows[3]=Json::array({91,92});
            const bool ok=send({{"op","return"},{"value",rows}});
            checked=ok!=(mode==Case::partialMatrix || mode==Case::unsafeFlags);
            if(mode==Case::cancelMatrix)return false;
            break;
        }
        case Case::text:
            checked=send({{"op","return"},{"value","retained"}});
            break;
        case Case::nullText:
            checked=send({{"op","original"}}) && send({{"op","return"},{"value",nullptr}});
            break;
        case Case::blankText:
            checked=send({{"op","return"},{"value",""}});
            break;
        case Case::writeTextArg:
            checked=!send({{"op","set"},{"index",0},{"value",77}});
            break;
        case Case::byteText: case Case::sameText: case Case::undoText:
        case Case::badText: case Case::invalidBytes: {
            const auto request=Json{{"op","result"}}.dump();
            auto result=[&](){
                std::size_t n{};
                const auto* data=api.request(api.context,request.data(),request.size(),&n);
                if(!data)throw std::runtime_error("optional text read failed");
                return Json::parse(data,data+n);
            };
            if(!send({{"op","original"}}) || result()!=Json{{"hex","ff61"}})return false;
            if(mode==Case::sameText){
                checked=send({{"op","return"},{"value",result()}});
                break;
            }
            if(!send({{"op","return"},{"value","first"}}) || result()!="first")return false;
            if(mode==Case::badText || mode==Case::invalidBytes){
                Json invalid=mode==Case::badText?Json(17):Json{{"hex","aa00bb"}};
                checked=!send({{"op","return"},{"value",invalid}});
                return true; // concealing the invalid write must not commit "first"
            }
            if(mode==Case::undoText){checked=true;return false;}
            checked=send({{"op","return"},{"value",{{"hex","fe62"}}}}) &&
                    result()==Json{{"hex","fe62"}};
            break;
        }
        case Case::empty:
            checked=send({{"op","return"},{"value",false}});
            break;
        case Case::keepOwner:
            checked=send({{"op","original"}}) && send({{"op","result"}});
            break;
        case Case::undoEmpty:
            checked=send({{"op","original"}}) && send({{"op","return"},{"value",false}});
            return false;
        case Case::badOwner:
            checked=!send({{"op","return"},{"value",42}});
            break;
        case Case::valid:
            checked = send(good);
            break;
        case Case::silent:
            checked = true;
            break;
        case Case::wrongSource:
            checked = !send({{"op", "return"}, {"value", {{"fromArg", 0}}}});
            break;
        case Case::after:
            if (!send({{"op", "original"}})) return false;
            [[fallthrough]];
        case Case::partial:
            checked = !send({{"op", "set"}, {"index", 0}, {"value", Json::array({91, "bad", 7})}})
                      && !send(good);
            break;
        case Case::draw: case Case::badColor: case Case::badCount: case Case::badLength: {
            if (!send({{"op", "original"}})) return false;
            const auto req = Json{{"op", "result"}}.dump();
            std::size_t n{};
            const auto* data = api.request(api.context, req.data(), req.size(), &n);
            if (!data) return false;
            auto result = Json::parse(data, data+n);
            auto& row = result.at(0);
            if (row.size()!=6 || row.at("uv").at(0).at(4)!=0.25 ||
                row.at("modulate_material")!=false || row.at("sort_distance")!=3.5 ||
                row.at("preserve_native_uv")!=true) return false;
            row["visible"]=true;
            row["color"][1]=mode==Case::badColor ? 1.5 : 0.125;
            if (mode==Case::badCount) result.push_back(Json(row));
            if (mode==Case::badLength) row["uv"][1]=Json::array({1,2});
            checked = send({{"op","return"},{"value",result}}) == (mode!=Case::badLength);
            break;
        }
        case Case::hit: case Case::badTriangle: case Case::badHeight: case Case::hitNull: {
            Json result = {{"triangle",mode==Case::badTriangle ? 2 : 1},
                           {"position",Json::array({1,mode==Case::badHeight ? 8 : 3,4})}};
            if (mode==Case::hitNull) result=nullptr;
            checked = send({{"op","return"},{"value",result}});
            break;
        }
        }
        return true;
    } catch (...) {
        return false;
    }
}

inline void run() {
    using namespace pal4::mods::v2;
    using Vec = std::array<float, 3>;
    install({{"hooks", {{"@engine/native::00000000000000ab.frame(i32)->i32", Json::object()}}}}, receive);
    struct Reset { ~Reset() { pal4::mods::v2::clear(); } } reset;
    using State=::pal4::portable::EffectRenderState;
    for(auto test:{Case::fx,Case::fxEdit,Case::fxKeep,Case::fxHidden,Case::fxFuture,
                   Case::fxCancel,Case::fxAbort,Case::fxExtra,Case::fxPartial,Case::fxHandle,
                   Case::fxFloat,Case::fxLow,Case::fxHigh,Case::fxCull,Case::fxBool,
                   Case::fxWrongFlag,Case::fxInvalidAfter,Case::fxMalformed}){
        mode=test;checked=false;
        unsigned calls{};
        State prior{};
        prior.particle_look.near_plane=-0.f;
        if(test==Case::fxFuture)prior.particle_look.scene_depth=42;
        if(test==Case::fxMalformed)prior.cull=static_cast<decltype(prior.cull)>(4);
        auto body=[&]{++calls;return prior;};
        Slot owner{Kind::object,0,true,true,&prior};
        const auto out=values::effect_state<State>(0xab,owner,&owner,1,body);
        const bool edit=test==Case::fx || test==Case::fxEdit;
        if(!checked || calls!=(test==Case::fx ? 0u : 1u) || int(out.source)!=(edit ? 0 : 4) ||
           int(out.destination)!=(edit ? 9 : 5) || out.blend==edit || out.depth_test==edit ||
           out.depth_write!=edit || int(out.cull)!=(edit ? 3 : int(prior.cull)) ||
           out.particle_look.scene_depth!=prior.particle_look.scene_depth ||
           out.particle_look.optimized || out.particle_look.daylight!=1.f ||
           out.particle_look.distance_radius!=1200.f ||
           (test!=Case::fx && !std::signbit(out.particle_look.near_plane)))
            throw std::runtime_error("effect result authorization, opacity, rollback or original count");
    }
    using Action=::pal4::portable::CombatViewAction;
    for(auto test:{Case::focus,Case::focusAfter,Case::focusKeep,Case::focusHidden,Case::focusInvalid,
                   Case::focusEmpty,Case::focusWrongStage,Case::focusNoTarget,Case::focusNegative,
                   Case::focusLarge,Case::focusBool,Case::focusFraction,Case::focusExtra,Case::focusMissing,
                   Case::focusReject,Case::focusRollback,Case::focusFuture,Case::focusBadAfter}){
        mode=test;checked=false;
        unsigned calls{};std::uint32_t task=64;
        const std::string kind=test==Case::focusFuture?"new-action":"magic",stage="perform";
        auto body=[&]{++calls;return Action{kind,stage,42};};
        Slot args[]={::pal4::mods::v2::bind(task)};
        // An object-like receiver would otherwise be exposed as a handle.
        Slot owner{Kind::object,0,true,true,&task};
        const auto out=values::closed_tags<Action>(0xab,owner,args,1,body);
        const bool edit=test==Case::focus || test==Case::focusAfter;
        const bool empty=test==Case::focusEmpty;
        if(!checked || calls!=((test==Case::focus || empty)?0u:1u) || task!=64)
            throw std::runtime_error("action domain or original count");
        if(edit){
            if(out.kind!="stunt" || out.stage!="return" || out.target!=91 ||
               out.kind.data()!=values::ClosedTags<Action>::find("stunt","return",91)->kind.data() ||
               out.stage.data()!=values::ClosedTags<Action>::find("stunt","return",91)->stage.data())
                throw std::runtime_error("action label must use static storage");
            ::pal4::portable::CombatFocusFrame focus;
            focus.partyHp[14]=5;
            focus.append(14,out,false);
            if(focus.target || focus.acting!=14 || focus.kind!="stunt")
                throw std::runtime_error("unknown presentation target must be filtered");
            focus.enemyHp[91]=20;
            focus.append(14,out,false);
            if(focus.target!=91)throw std::runtime_error("present action token lost");
        }else if(empty){
            if(out || !out.stage.empty() || out.target)throw std::runtime_error("empty action");
        }else if(out.kind.data()!=kind.data() || out.stage.data()!=stage.data() || out.target!=42){
            throw std::runtime_error("action failed to preserve original storage");
        }
    }

    // Same member types and sizes as the host records. No librw dependency.
    struct ByteColor {std::uint8_t red,green,blue,alpha;};
    for(auto test:{Case::rgba,Case::rgbaAfter,Case::rgbaCancel,Case::rgbaLow,Case::rgbaHigh,
                   Case::rgbaFraction,Case::rgbaBoolean,Case::rgbaShape,Case::rgbaExtra,
                   Case::rgbaArg,Case::rgbaBadAfter,Case::rgbaMissing}){
        mode=test;checked=false;
        unsigned calls{};int arg=81;
        auto body=[&]{++calls;return ByteColor{1,2,3,4};};
        Slot args[]={::pal4::mods::v2::bind(arg)};
        const auto color=values::rgba8<ByteColor>(0xab,{},args,1,body);
        const bool edit=test==Case::rgba || test==Case::rgbaAfter;
        if(!checked || calls!=(test==Case::rgba?0u:1u) || arg!=81 ||
           color.red!=(edit?0:1) || color.green!=(edit?255:2) ||
           color.blue!=(edit?32:3) || color.alpha!=(edit?128:4))
            throw std::runtime_error("RGBA8 replacement, rollback or original count");
    }
    struct Point {float x,y,z;};
    struct Transform {
        Point right;std::uint32_t flags;
        Point up;std::uint32_t padding1;
        Point at;std::uint32_t padding2;
        Point pos;std::uint32_t padding3;
    };
    {
        mode=Case::vector;checked=false;
        unsigned calls{};
        auto body=[&]{++calls;return Point{};};
        const auto v=values::vector3<Point>(0xab,{},nullptr,0,body);
        if(!checked || calls || v.x!=3 || v.y!=2 || v.z!=-1)
            throw std::runtime_error("G10 vector replacement");
    }
    for(auto test:{Case::affine,Case::roundTrip,Case::singular,Case::badScale,Case::outOfRange,
                   Case::partialMatrix,Case::editInput,Case::unsafeFlags,Case::cancelMatrix}) {
        mode=test;checked=false;
        unsigned calls{};int arg=7;
        auto body=[&] {
            ++calls;
            return Transform{{1,0,0},0x20003,{0,1,0},9,{0,0,1},8,{55,66,77},7};
        };
        Slot arguments[]={::pal4::mods::v2::bind(arg)};
        auto result=values::affine3<Transform>(0xab,{},arguments,1,body);
        if(!checked || calls!=(mode==Case::affine?0u:1u) || arg!=7)
            throw std::runtime_error("G10 affine call count or input mutation");
        if(mode==Case::affine){
            if(result.flags!=0 || result.at.z!=-1 || result.right.x!=2 || result.pos.z!=30)
                throw std::runtime_error("G10 affine replacement kept identity or lost fields");
        }else if(result.flags!=0x20003 || result.right.x!=1 || result.at.z!=1 ||
                 result.pos.x!=55 || result.pos.z!=77 || result.padding3!=7)
            throw std::runtime_error("G10 matrix did not preserve original");
    }
    std::optional<std::string_view> keep;
    for(auto test:{Case::text,Case::byteText,Case::sameText,Case::undoText,Case::nullText,
                   Case::blankText,Case::badText,Case::invalidBytes,Case::writeTextArg}){
        mode=test;checked=false;
        const std::string native="\xff" "a";
        unsigned calls{};int arg=4;
        auto body=[&]()->std::optional<std::string_view>{++calls;return std::string_view(native);};
        Slot inputs[]={::pal4::mods::v2::bind(arg)};
        auto result=values::optional_text<std::optional<std::string_view>>(0xab,{},inputs,1,body);
        const bool replaced=mode==Case::text || mode==Case::blankText;
        if(!checked || calls!=(replaced?0u:1u) || arg!=4)
            throw std::runtime_error("G9 text call count or unsafe argument mutation");
        if(mode==Case::text)keep=result;
        else if(mode==Case::byteText){
            if(!result || *result!="\xfe" "b")throw std::runtime_error("G9 text bytes");
        }else if(mode==Case::nullText){
            if(result)throw std::runtime_error("G9 text null");
        }else if(mode==Case::blankText){
            if(!result || !result->empty())throw std::runtime_error("G9 text blank");
        }else if(!result || result->data()!=native.data() || *result!=native)
            throw std::runtime_error("G9 text lost native provenance");
    }
    if(!keep || *keep!="retained")throw std::runtime_error("G9 text not stable");
    for (auto test : {Case::valid, Case::wrongSource, Case::partial, Case::silent, Case::after}) {
        mode = test;
        checked = false;
        unsigned calls{};
        Vec destination{9, 7, 5}, operand{1, 2, 3};
        auto body = [&] {
            ++calls;
            for (std::size_t i = 0; i < operand.size(); ++i) destination[i] -= operand[i];
            return &operand;
        };
        Slot args[]{pal4::mods::v2::bind(destination, true), pal4::mods::v2::bind(operand, true)};
        auto* result = borrowed<Vec*>(0xab, {}, args, 2, body, {{1u, std::addressof(operand)}});
        const bool replace = test == Case::valid;
        if (!checked || result != &operand || calls != (replace ? 0u : 1u) ||
            destination != (replace ? Vec{9, 7, 5} : Vec{8, 5, 2}))
            throw std::runtime_error("P3 frame borrow/rollback");
    }
    for(auto test:{Case::empty,Case::keepOwner,Case::undoEmpty,Case::badOwner,Case::silent}){
        mode=test;
        checked=false;
        unsigned calls{};
        auto body=[&]{++calls; return std::make_unique<int>(7);};
        auto owner=nullable_result<std::unique_ptr<int>>(0xab,{},nullptr,0,body);
        if(!checked || (test==Case::empty ? calls!=0 || bool(owner) : calls!=1 || !owner || *owner!=7))
            throw std::runtime_error("P15 nullable owner/rollback");
    }
    using Draws = std::vector<pal4::portable::DrawAppearance>;
    using Hit = std::optional<pal4::portable::FloorHit>;
    for (auto test : {Case::draw, Case::badColor, Case::badCount, Case::badLength}) {
        mode=test;
        checked=false;
        unsigned calls{};
        auto body = [&] {
            ++calls;
            Draws rows(1);
            rows[0].sort_distance=3.5f;
            rows[0].uv[0][4]=0.25f;
            rows[0].modulate_material=false;
            rows[0].preserve_native_uv=true;
            return rows;
        };
        const auto result=values::appearance<Draws>(0xab, {},nullptr,0,body,[]{return 1u;});
        if (!checked || calls!=1 || result.size()!=1 || result[0].visible!=(test==Case::draw) ||
            result[0].color[1]!=(test==Case::draw ? 0.125f : 0.f) || result[0].uv[0][4]!=0.25f ||
            result[0].sort_distance!=3.5f || result[0].modulate_material!=false || !result[0].preserve_native_uv)
            throw std::runtime_error("P3 draw lossless projection");
    }
    for (auto test : {Case::hit, Case::badTriangle, Case::badHeight, Case::hitNull}) {
        mode=test;
        checked=false;
        unsigned calls{};
        auto body = [&]() -> Hit {++calls; return pal4::portable::FloorHit{{1,2,4},0};};
        const auto result=values::floor_query<Hit>(0xab, {},nullptr,0,body,2,Vec{1,2,4},2.f,2.f,false);
        const bool rejected=test==Case::badTriangle || test==Case::badHeight;
        if (!checked || calls!=(rejected?1u:0u) || bool(result)!=(test!=Case::hitNull) ||
            (result && (result->triangle!=(rejected?0u:1u) || result->position[1]!=(rejected?2.f:3.f))))
            throw std::runtime_error("P3 floor bounds");
    }
}
} // namespace semantic_frame_checks
