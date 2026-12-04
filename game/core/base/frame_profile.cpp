#include "core/base/frame_profile.h"
#include "core/effects/render_profile_detail.h"
#include "core/base/diagnostic_snapshots.h"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace pal4::portable::profile {
std::string Recorder::Request(std::string_view command) {
    if(command.starts_with("DIAG "))return diagnostic_snapshots.Request(command);
    std::istringstream input{std::string(command)};std::string verb;input>>verb;
    if(verb=="RENDER_DETAIL"){
        std::string value,extra;input>>value;
        if((value!="ON"&&value!="OFF")||(input>>extra))return "{\"error\":\"expected RENDER_DETAIL ON or OFF\"}";
        render_detail_enabled.store(value=="ON",std::memory_order_relaxed);
        return "{\"ok\":true}";
    }
    if(verb=="START" || verb=="STOP"){enabled=verb=="START";return "{\"ok\":true}";}
    std::ostringstream out;out<<std::setprecision(17);
    if(verb=="STATUS"){
        std::lock_guard lock(mutex_);
        const auto* stage=in_progress_stage.load(std::memory_order_relaxed);
        out<<"{\"schema\":1,\"enabled\":"<<(enabled?"true":"false")<<",\"stage\":"<<std::quoted(stage?stage:"")<<",\"latest\":"<<latest_
           <<",\"in_progress\":"<<in_progress.load()<<",\"oldest\":"<<(latest_?std::max<std::uint64_t>(1,latest_>=capacity?latest_-capacity+1:1):0)
           <<",\"capacity\":"<<capacity<<",\"events_per_frame\":512,\"gpu_unavailable_value\":-1}";return out.str();
    }
    std::uint64_t id=0;unsigned offset=0;
    if((verb!="FRAME" && verb!="DRAWS") || !(input>>id>>offset))return "{\"error\":\"expected STATUS, FRAME or DRAWS id offset\"}";
    static thread_local Frame snapshot;
    {
        std::lock_guard lock(mutex_);
        if(!id)id=latest_;
        const auto& source=frames_[id%capacity];
        if(!id || source.id!=id)return "{\"error\":\"frame expired or unavailable\"}";
        snapshot=source;
    }
    const auto& f=snapshot;
    if(verb=="DRAWS"){
        if(offset>f.draw_count)return "{\"error\":\"invalid offset\"}";
        const auto end=std::min(f.draw_count,offset+32);
        out<<"{\"id\":"<<id<<",\"offset\":"<<offset<<",\"next\":"<<(end<f.draw_count?static_cast<int>(end):-1)<<",\"draw_calls\":[";
        for(unsigned i=offset;i<end;++i){const auto& d=f.draw_calls[i];if(i!=offset)out<<',';
            out<<"{\"vertices\":"<<d.vertices<<",\"first\":"<<d.first<<",\"program\":"<<d.program<<",\"texture0\":"<<d.texture0<<",\"texture1\":"<<d.texture1<<",\"kind\":"<<d.kind<<'}';}
        out<<"]}";return out.str();
    }
    if(offset>f.count)return "{\"error\":\"invalid offset\"}";
    const auto end=std::min(f.count,offset+16);
    out<<"{\"schema\":1,\"id\":"<<id<<",\"start_ms\":"<<f.start_ms<<",\"cpu_ms\":"<<f.cpu_ms
       <<",\"interval_ms\":"<<f.interval_ms<<",\"gpu_ms\":"<<f.gpu_ms<<",\"gpu_state\":"<<f.gpu_state<<",\"simulation_frames\":"<<snapshot.simulation_frames<<",\"simulation_seconds\":"<<snapshot.simulation_seconds<<",\"debug_timing\":"<<(snapshot.debug_timing?"true":"false")<<",\"particle_updates\":"<<f.particle_updates<<",\"particle_tank_packs\":"<<f.particle_tank_packs<<",\"particle_collection_updates\":"<<f.particle_collection_updates<<",\"particle_simulate_ms\":"<<f.particle_simulate_ms<<",\"particle_tank_pack_ms\":"<<f.particle_tank_pack_ms<<",\"draws\":"<<f.draws
       <<",\"scene\":"<<std::quoted(f.scene.data())<<",\"width\":"<<f.width<<",\"height\":"<<f.height<<",\"samples\":"<<f.samples
       <<",\"draw_records_dropped\":"<<f.draw_dropped<<",\"triangles\":"<<f.triangles<<",\"upload_bytes\":"<<f.upload_bytes<<",\"shader_compiles\":"<<f.shader_compiles
       <<",\"package_decoded_bytes\":"<<f.package_bytes<<",\"dropped_events\":"<<f.dropped<<",\"event_count\":"<<f.count
       <<",\"offset\":"<<offset<<",\"next\":"<<(end<f.count?static_cast<int>(end):-1)<<",\"events\":[";
    for(unsigned i=offset;i<end;++i){const auto& e=f.events[i];if(i!=offset)out<<',';
        out<<"{\"name\":"<<std::quoted(e.name.data())<<",\"start_ms\":"<<e.start_ms<<",\"duration_ms\":"<<e.duration_ms<<",\"depth\":"<<e.depth<<'}';}
    out<<"]}";return out.str();
}
}
