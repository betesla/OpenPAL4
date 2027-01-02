#include "pad_replay.h"
#include "camera_sweep.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace pal4::switch_game::bench;
static bool Held(const PadReplay& replay, PadKey key) {
    return replay.State().keys[static_cast<unsigned>(key)];
}
static void Rejected(const std::string& script) {
    PadReplay replay;
    std::istringstream in(script);
    bool rejected = false;
    try { replay.Start(in, 0, 1000); } catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected && !replay.Running());
}
int main() {
    {
        CameraSweep quick;
        quick.Start(true);
        float yaw=0;
        for (unsigned t=0;t<9000;t+=40) {
            quick.Step(t);
            const float axis=quick.Axis();
            assert(axis==(t<1000 || t>=7000 ? 0.f : t<3000 ? 1.f : -1.f));
            yaw+=axis*.05f;
            quick.Observe({std::sin(yaw),0,std::cos(yaw)});
        }
        std::ostringstream result;
        assert(quick.Verify(result));
        CameraSweep turning, blocked, timedOut;
        for (auto* test : {&turning, &blocked, &timedOut}) test->Start();
        float heading = 0;
        for (unsigned t = 0; t < 22000; t += 40) {
            turning.Step(t); blocked.Step(t);
            const float axis = turning.Axis();
            if (t < 4000 || t >= 20000) assert(axis == 0);
            else if (t < 8000 || t >= 16000) assert(axis > .5f);
            else assert(axis < -.5f);
            heading += axis * .05f;
            turning.Observe({std::sin(heading),0,std::cos(heading)});
            blocked.Observe({0,0,1});
        }
        timedOut.Step(25000);
        std::ostringstream report;
        assert(turning.Verify(report) && !blocked.Verify(report) && !timedOut.Verify(report));
        assert(!timedOut.Axis() && report.str().find("right_rad=") != std::string::npos);
    }
    {
        PadReplay replay;
        std::istringstream in("KEY A TAP\nSTICK LEFT 123 -456\nKEY X DOWN\nWAIT 100\nKEY X UP\nRELEASE_ALL\n");
        replay.Start(in, 1000, 2000);
        assert(replay.Step(1000) && Held(replay, PadKey::A));
        assert(replay.Step(1016) && !Held(replay, PadKey::A));
        assert(replay.Step(1032) && Held(replay, PadKey::X));
        assert(replay.State().lx == 123 && replay.State().ly == -456);
        assert(replay.Step(1131) && Held(replay, PadKey::X));
        assert(replay.Step(1132) && !Held(replay, PadKey::X) && replay.State().lx == 0);
        assert(!replay.Step(1148) && !replay.Running());
    }
    {
        PadReplay replay;
        std::istringstream in("KEY PLUS DOWN\nSTICK RIGHT -32768 32767\nWAIT 100\n");
        replay.Start(in, 0, 50);
        assert(replay.Step(0) && Held(replay, PadKey::Plus));
        assert(replay.State().rx == -32768 && replay.State().ry == 32767);
        assert(!replay.Step(50) && !Held(replay, PadKey::Plus) && replay.State().rx == 0);
    }
    {
        PadReplay replay;
        std::istringstream in("KEY UP DOWN\nWAIT 100\n"), second("KEY B\n");
        replay.Start(in, 10, 1000);
        bool rejected = false;
        try { replay.Start(second, 10, 1000); } catch (const std::logic_error&) { rejected = true; }
        assert(rejected && replay.Step(10) && Held(replay, PadKey::Up));
        assert(!replay.Step(9) && !Held(replay, PadKey::Up));
        std::istringstream third("KEY B\n");
        replay.Start(third, 20, 1000);
        assert(replay.Step(20) && Held(replay, PadKey::B));
        replay.Stop();
        assert(!replay.Running() && !Held(replay, PadKey::B));
    }
    Rejected(""); Rejected("KEY Z TAP\n"); Rejected("KEY A TAP extra\n");
    Rejected("STICK LEFT 32768 0\n"); Rejected("STICK LEFT 0x1 0\n");
    Rejected("WAIT 0\n"); Rejected("WAIT 60001\n"); Rejected(std::string(161, 'x'));
    Rejected("KEY A DOWN\nKEY A TAP\n");
    Rejected(std::string("KEY A DOWN\n") + "INVALID\n");
}
