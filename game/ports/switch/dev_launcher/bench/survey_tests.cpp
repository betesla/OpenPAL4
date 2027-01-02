#include "seed.h"
#include "survey.h"
#include "gate_walk.h"
#include "field_walk.h"
#include <chrono>
#include <iterator>

namespace {
using namespace pal4::switch_game::bench;
namespace fs=std::filesystem;
void Check(bool value) {
    if (!value) throw std::logic_error("survey contract failed");
}
template<class F> void Reject(F f) {
    try { f(); } catch (const std::runtime_error&) { return; }
    throw std::logic_error("accepted invalid survey data");
}
void TestWalk() {
    for (const auto* text:{"","0 0 1\n","0 0 0\n1 1 0\n","0 0 1\n1 2 3\n",
                           "0 0 1\nnan 1 0","0 0 1\n10 1 0 command","0 0 1\n100001 1 0"})
        Reject([&]{FieldWalk invalid;invalid.Load(text);});
    FieldWalk route;
    route.Load("0 0 1\r\n0 100 0\r\n0 200 1\r\n");
    std::ostringstream evidence;
    unsigned t{},frames{};
    auto point=[&](float z,float angle) {
        t+=50;
        route.Observe(t,1000,{0,20,z},{std::sin(angle),0,std::cos(angle)});
        ++frames;
    };
    Reject([&]{point(100,0);});
    point(0,0);
    t+=5000;
    point(0,0);
    t+=350;
    point(0,0);
    Check(route.Camera()>.5f);
    for (int i=1;i<=127;i++) point(0,.05f*i);
    Check(route.Camera()>0 && route.Camera()<.5f);
    auto travel=[&](float z,float angle) {
        float x{},y{};
        route.Steer({0,20,z-50},{1,0,0},{0,0,1},x,y);
        Check(!x && y==1);
        point(z,angle);
    };
    travel(50,6.4f);
    travel(100,6.5f);
    travel(150,6.6f);
    travel(200,6.7f);
    Check(!route.Camera());
    t+=350;
    point(200,6.7f);
    for (int i=1;i<=120;i++) point(200,6.7f+i*.05f);
    Reject([&]{route.Report(evidence,frames);}); // more than 340 degrees is not a full turn
    for (int i=121;i<=127;i++) point(200,6.7f+i*.05f);
    Check(!route.Camera());
    Reject([&]{route.Report(evidence,frames-1);});
    route.Report(evidence,frames);
    route.Report(evidence,frames,"walkflat");
    Reject([&]{route.Report(evidence,frames,"walklow");});
    route.Trace(evidence);
    Check(evidence.str().find("walk_route targets=3 turns=2 holds=2")!=std::string::npos &&
          evidence.str().find("walk_target 1 0 100 0")!=std::string::npos &&
          evidence.str().find("walk_point ")!=std::string::npos);
}
void Test(const fs::path& root) {
    TestWalk();
    const std::string data(133055,'x');
    pal4::launcher::DataSha256 sum;
    sum.Update(data.data(),data.size());
    const auto digest=sum.Finish();
    const std::string header="d1--001 Q01 Q01 Q01 move 32 3 133055 ";
    const auto parse=[&](std::string text,std::uint64_t bytes=133060) {
        std::istringstream table(text);
        return SurveyEntry::Read(table,"d1--001",bytes);
    };
    const auto line=header+digest+"\n";
    const auto row=parse(line+"d1--002 COMBATWORLD M03B M03B battle 24 3 133055 "+digest);
    Check(row.Matches(row.logical,"q01") && !row.Matches(row.logical,"q01y"));
    std::istringstream opts(row.Options());
    const auto trial=Trial::Read(opts);
    Check(trial.slot==3 && trial.seconds==32 && trial.sweep && !trial.detail && !trial.profile);
    const auto gate=parse("d1--001 M19 1 1 gate 42 0 1 "+digest);
    const auto quick=parse("d1--001 M19 1 1 move 9 0 1 "+digest);
    std::istringstream quickOptions(quick.Options());
    Check(quick.Screening() && Trial::Read(quickOptions).sweep && !gate.Screening());
    Reject([&]{parse("d1--001 M19 1 1 gate 9 0 1 "+digest);});
    Reject([&]{parse("d1--001 M19 1 1 move 10 0 1 "+digest);});
    for (const std::string mode:{"walk","walkprof","walklow","walkflat"}) {
        const auto walkCase=parse("d1--001 Q02 Q02 Q02 "+mode+" 180 0 1 "+digest);
        std::istringstream walkOptions(walkCase.Options());
        const auto run=Trial::Read(walkOptions);
        Check(!run.sweep && run.shadows && !run.detail && !run.route && run.profile==(mode=="walkprof"));
        Reject([&]{parse("d1--001 Q02 N02 N02 "+mode+" 180 0 1 "+digest);});
    }
    std::istringstream gateOptions(gate.Options());
    const auto standardGate=Trial::Read(gateOptions);
    Check(!standardGate.sweep && !standardGate.shadows && !trial.shadows);
    for (const auto& prefix:{header,std::string("d1--001 M19 1 1 gate 42 0 1 ")}) {
        std::istringstream original(parse(prefix+digest+" original").Options());
        const auto opt=Trial::Read(original);
        Check(opt.shadows && !opt.detail && !opt.profile && !opt.route && opt.sweep==(prefix==header));
        Reject([&]{parse(prefix+digest+" original 1");});
        Reject([&]{parse(prefix+digest+" custom");});
    }
    Reject([&]{parse("d1--001 M19 2 2 gate 42 0 1 "+digest);});
    Reject([&]{parse("d1--001 M19 1 1 gate 61 0 1 "+digest);});
    GateWalk walk;
    std::ostringstream evidence;
    float x{},y{};
    auto point=[&](unsigned t,float px,float py,float pz) {
        walk.Input(t,100,{px,py,pz},{1,0,0},{0,0,1},x,y);
    };
    Reject([&]{point(1,7375,-1389,-6075);});
    point(1,12250,-2024,-15094);
    Check(!x && !y);
    point(201,12250,-2024,-15094);
    Check(x<0 && y<0 && std::abs(std::hypot(x,y)-1)<.001f);
    point(220,12260,-2024,-15150);
    point(240,12290,-2024,-15190);
    point(260,12340,-2024,-15205);
    point(300,12450,-2024,-15230);
    point(340,12570,-2024,-15220);
    Check(x>0 && y>.9f);
    point(620,12486,-1833,-14500);
    point(670,12570,-1833,-14300);
    Reject([&]{point(700,12670,-2024,-14170);});
    point(710,12670,-1837,-14170);
    point(770,12570,-1833,-14300);
    point(810,12486,-1833,-14500);
    Check(y<-.9f);
    Reject([&]{walk.Report(evidence);});
    point(910,12570,-2024,-15220);
    walk.Report(evidence);
    Check(evidence.str().find("ascents=1 descents=1 samples=13")!=std::string::npos);
    const auto desert=parse("d1--001 M11 1 1 move 45 0 1 "+digest);
    FieldControl control;
    control.Observe(desert,true,false);
    Check(!control.AwaitRelease(0,1000));
    Reject([&]{control.Observe(row,false,true);});
    Reject([&]{control.Observe(desert,false,false);});
    control.Observe(desert,false,true);
    Check(control.AwaitRelease(0,1000) && control.AwaitRelease(11999,1000));
    Check(!control.AwaitRelease(12000,1000) && !control.AwaitRelease(0,0));
    Reject([&]{control.StormFrames();});
    control.Observe(desert,false,true);
    control.Observe(desert,true,false);
    Check(control.StormFrames()==2);
    Check(!control.AwaitRelease(10,1000));
    Reject([&]{parse("");});
    Reject([&]{parse(line+line);});
    Reject([&]{parse(line,133057);});
    Reject([&]{parse(line+"invalid\n");});
    Reject([&]{parse(header+digest+" extra");});
    Reject([&]{parse(header+std::string(64,'z'));});
    Reject([&]{parse("d1--001 Q01 .. Q01 move 31 0 1 "+digest);});
    Reject([&]{parse("d1--001 Q01 Q01 Q01 move 25 0 1 "+digest);});
    Reject([&]{parse("d1--001 Q01 Q01 Q01 story 32 -1 12 "+digest);});
    Reject([&]{parse("d1--001 COMBATWORLD M00 M00 battle 25 0 10 "+digest);});
    Reject([&]{parse("d1--001 COMBATWORLD M01 M01 still 25 0 10 "+digest);});
    Reject([&]{parse("d1--001 Q01 Q01 Q01 raw 31 3 133055 "+digest);});
    Reject([&]{parse(line+"d2--002 Q01 Q01 Q01 still 24 3 133055 "+digest);});
    Reject([&]{SurveyEntry::Suite("../d1--001");});
    Reject([&]{SurveyEntry::Suite("d1--a--b");});
    const auto src=root/"suite.bin", dest=root/"save"/"3.dat";
    std::ofstream(src,std::ios::binary)<<"abc"<<data<<"yz";
    CopyInput(src,dest,row.digest,row.offset,row.size);
    std::ifstream loaded(dest,std::ios::binary);
    Check(std::string(std::istreambuf_iterator<char>(loaded),{})==data);
    Reject([&]{CopyInput(src,dest,digest,3,data.size());});
    Reject([&]{CopyInput(src,root/"bad",digest,2,data.size());});
    Reject([&]{CopyInput(src,root/"short",digest,7,data.size());});
    Reject([&]{CopyInput(src,root/"offset",digest,7);});
    Reject([&]{CopyInput(src,root/"unsigned","",3,data.size());});
    Check(!fs::exists(root/"bad") && !fs::exists(root/"short"));
    CopyInput(src,root/"full");
    Check(fs::file_size(root/"full")==data.size()+5);
}
}
int main() {
    const auto root=fs::temp_directory_path()/
        ("pal4-survey-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(root));
    struct Cleanup { fs::path path; ~Cleanup() { std::error_code ec;fs::remove_all(path,ec); } } cleanup{root};
    Test(root);
}
