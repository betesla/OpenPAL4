#include "trial.h"
#include "present_log.h"
#include "scene_view_trace.h"
#include "../../gpu_timestamp.h"
#include <algorithm>
#include <sstream>

using pal4::switch_game::bench::Trial;
namespace {
Trial parse(const char *line) {
    std::istringstream in(line);
    return Trial::Read(in);
}
void check(bool valid) {
    if (!valid) throw std::logic_error("Switch benchmark trial failed");
}
}

int main() {
    pal4::switch_game::bench::PresentLog<2> log;
    check(log.Prefix().empty());
    log.Append(101);
    const auto prefix=log.Prefix();
    log.Append(104);
    log.Append(105);
    std::ostringstream early,finalTicks;
    pal4::switch_game::bench::WriteTicks(early,1000,100,prefix);
    pal4::switch_game::bench::WriteTicks(finalTicks,1000,100,log.Prefix());
    check(early.str()=="1000 100\n101\n");
    check(finalTicks.str()=="1000 100\n101\n104\n");
    pal4::switch_game::bench::SceneViewTrace views;
    check(!views.Verified());
    check(views.Observe(0,0,1280,720,1280,720) && views.Verified());
    check(!views.Observe(0,0,1280,720,960,540));
    check(!views.Observe(0,0,960,540,1280,720));
    check(!views.Observe(1,0,1280,720,1280,720));
    check(!views.Observe(0,-1,1280,720,1280,720));
    check(views.Observe(0,0,1280,720,1280,720) && !views.Verified());
    check(views.observed==6 && views.mismatches==4);
    using pal4::switch_game::GpuTickNanoseconds;
    constexpr auto gm20b = "NVIDIA Tegra X1 (NVK gm20b)";
    static_assert(GpuTickNanoseconds(0x10de,gm20b,1.) * 384 == 625.);
    static_assert(GpuTickNanoseconds(0x10de,gm20b,1.62) == 1.62);
    static_assert(GpuTickNanoseconds(0x10de,"Other",1.) == 1.);
    static_assert(GpuTickNanoseconds(0,gm20b,1.) == 1.);
    const auto stationary = parse("case1 89 42 0 0 0\n");
    check(!stationary.detail && !stationary.sweep);
    check(parse("case1 79 25 0 0 0 0 1 0 1").sweep);
    const auto smooth = parse("case1 89 42 0 0 0 0 1 0\n");
    check(smooth.detail == 1);
    check(parse("case1 8 18 1 0 0 1 2").detail == 2);
    check(stationary.culling == 0 && stationary.StartAt("Q01", "N02", 11500, false));
    check(!stationary.PartialRoute(5, true));
    const auto cave = parse("case1 93 45 0 1 1 1");
    check(cave.StartAt("M01", "1", 11100, true) && !cave.StartAt("M01", "1", 10600, true));
    const auto outside = parse("case1 94 42 1 0 2 2");
    check(!outside.StartAt("Q01", "N02", 11500, true));
    check(!outside.StartAt("Q01", "Q01", 11500, false));
    check(outside.StartAt("Q01", "Q01", 11500, true));
    check(outside.PartialRoute(5, true) && !outside.PartialRoute(5, false) && !outside.PartialRoute(1, true));
    check(outside.CompletedRoute(0,"M02/1",20200) && cave.CompletedRoute(0,"M02/1",20200));
    check(!stationary.CompletedRoute(0,"M02/1",20200));
    check(!outside.CompletedRoute(5,"M02/1",20200) && !outside.CompletedRoute(1,"M02/1",20200));
    check(!outside.CompletedRoute(0,"Q01/Q01",20200) && !outside.CompletedRoute(0,"M02/1",11500));
    const auto arrival = parse("case1 94 360 0 0 2 0 0 0 0 45");
    check(arrival.arrivalDwell == 45 && !arrival.PartialRoute(5, true));
    check(arrival.CompletedRoute(0,"M02/1",20200));
    for (const auto &t : {stationary, cave, outside, arrival}) {
        const auto args = t.Arguments("qa.nro", "sd");
        const auto has = [&](const char *arg){ return std::find(args.begin(), args.end(), arg) != args.end(); };
        check(has("--test-realtime-departure") == bool(t.route));
        check(has("--test-departure-from-save") == bool(t.route));
        check(has("--test-departure-tail") == (t.route == 2));
        check(has("--hidden") == bool(t.arrivalDwell));
        check(has("--test-departure-dwell") == bool(t.arrivalDwell));
        if (t.arrivalDwell) check(args.back()=="45");
        check(has("--profile-frames") == t.profile && has("--original-shadows") == t.shadows);
    }
    for (const auto *line : {"../live 93 42 0 0 0", "case 2 42 0 0 0", "case 93 5 1 0 0",
                             "case 93 42 0 0 3", "case 94 42 0 0 1 2", "case 93 42 0 0 0 x",
                             "case 93 42 0 0 0 3 extra", "case 100 42 0 0 0", "case 89 42 0 0",
                             "case 89 42 0 0 0 0 3", "case 89 42 0 0 0 0 0 11",
                             "case 89 42 0 0 0 0 1 432", "case 89 42 0 0 0 0 1 540", "case 79 24 0 0 0 0 1 0 1",
                             "case 94 32 0 0 2 0 0 0 1", "case 79 30 0 0 0 0 0 0 2",
                             "case 79 30 0 0 0 0 0 0 1 0", "case 94 30 0 0 0 0 0 0 0 10",
                             "case 94 30 0 0 2 0 0 0 0 30", "case 94 360 0 0 2 0 0 0 0 301",
                             "case 94 30 0 0 2 0 0 0 0 0", "case 94 30 0 0 2 0 0 0 0 5 x"}) {
        try { parse(line); return 1; }
        catch (const std::runtime_error &) {}
    }
}
