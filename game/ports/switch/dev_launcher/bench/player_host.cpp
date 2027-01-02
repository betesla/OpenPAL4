#include "app/sdl/player_host.h"
#include "core/saves/settings.h"
#include "ports/switch/frame_workers.h"
#include "ports/switch/error_recovery.h"
#include "trial.h"
#include "camera_sweep.h"
#include "seed.h"
#include "present_trace.h"
#include "scene_view_trace.h"
#include "survey_runtime.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <stdexcept>

namespace pal4::sdl_game {
namespace {
namespace fs = std::filesystem;
namespace qa = pal4::switch_game::bench;
struct Host final : PlayerHost {
    fs::path logs, saves;
    std::uint64_t firstScene{}, start = armGetSystemTick();
    qa::Trial trial;
    qa::CameraSweep sweep;
    qa::SurveyRuntime survey;
    ~Host() override { qa::activeSweep = nullptr; qa::activeSurvey = nullptr; }
    void PrepareTrial(const fs::path& base,std::string_view name) {
        qa::sceneViews={};
        logs = base / "runs" / name;
        fs::path source;
        auto& entry = survey.entry;
        std::ifstream input(logs / "options.txt");
        if (!input && name.find("--") != name.npos) {
            const auto suite = qa::SurveyEntry::Suite(name);
            source = base / "surveys" / (suite + ".bin");
            std::ifstream index(base / "surveys" / (suite + ".txt"));
            entry = qa::SurveyEntry::Read(index,name,fs::file_size(source));
            if (entry.Walking()) {
                const auto path=base / "surveys" / (suite + ".route");
                const auto bytes=fs::file_size(path);
                if (!bytes || bytes>qa::FieldWalk::maxBytes) throw std::runtime_error("invalid walk route size");
                std::string route(static_cast<std::size_t>(bytes),'\0');
                std::ifstream file(path,std::ios::binary);
                if (!file.read(route.data(),route.size()) || file.peek()!=std::char_traits<char>::eof() || file.bad())
                    throw std::runtime_error("cannot read walk route");
                survey.LoadWalk(route);
            }
            if (entry.mode=="story" && !qa::IsStoryTrial(entry.world,entry.logical))
                throw std::runtime_error("unknown story camera");
            if (!fs::create_directories(logs)) throw std::runtime_error("reused survey case");
            const auto options=entry.Options();
            std::ofstream output(logs / "options.txt");
            output<<options;
            output.close();
            if (!output) throw std::runtime_error("cannot write survey options");
            std::istringstream row(options);
            trial=qa::Trial::Read(row);
            qa::activeSurvey=&survey;
        } else trial=qa::Trial::Read(input);
        const auto dat = std::to_string(trial.slot) + ".dat";
        if (source.empty()) source=base / "cases" / trial.fixture / "switch/pal4-vulkan/save" / dat;
        if (!fs::is_regular_file(source)) throw std::runtime_error("missing imported test slot");
        saves = logs / "player";
        if (!fs::create_directory(saves)) throw std::runtime_error("reused player directory");
        qa::CopyInput(source, saves / "save" / dat,entry.digest,entry.offset,entry.size);
    }
    bool expired{};
    std::string scene;
    int presentedStory{};
    PlayerStartupDefaults Defaults() const override {
        return {"sdmc:/switch/pal4-test/PAL4/gamedata", logs, saves, {}, 1280, 720, true, "hos"};
    }
    fs::path ResolvePath(const fs::path &path) const override { return path; }
    fs::path ShaderPath(std::string_view name) const override { return fs::path("romfs:/shaders") / name; }
    bool NeedsSdlVideo() const override { return false; }
    bool LiveStatus() const override { return false; }
    bool Poll(std::ostream &out) override {
        if (!appletMainLoop()) return false;
        const auto now = armGetSystemTick();
        if (!firstScene) return now - start < armGetSystemTickFreq() * 180;
        if (trial.sweep) sweep.Step((now - firstScene) * 1000 / armGetSystemTickFreq());
        const auto hz=armGetSystemTickFreq();
        const auto duration=hz*trial.seconds;
        const auto elapsed=now-firstScene;
        expired=elapsed>=duration &&
                !(qa::activeSurvey && survey.AwaitRelease(elapsed-duration,hz));
        if (expired && trial.route) {
            // A route can expire during movie playback. Preserve diagnostic
            // evidence before shutdown, never an OK result or a survey input.
            const auto prefix = qa::presented.Prefix();
            std::ofstream partial(logs / "route-prefix.txt");
            qa::WriteTicks(partial,hz,firstScene,prefix);
            partial.close();
            out << "route timer expired prefix=" << prefix.size()
                << " written=" << bool(partial) << std::endl;
        }
        return !expired;
    }
    void PresentedScene(std::string_view world, std::string_view area, int story,
                        bool enabled, std::ostream &out) override {
        const bool begin = !firstScene && trial.StartAt(world, area, story, enabled);
        presentedStory = story;
        if (begin) firstScene = armGetSystemTick();
        if (begin && trial.sweep) {
            sweep.Start(trial.seconds==qa::Trial::screenSeconds);
            qa::activeSweep = &sweep;
        }
        if (!begin && scene.size() == world.size() + area.size() + 1 && scene.starts_with(world) &&
            scene[world.size()] == '/' && scene.ends_with(area)) return;
        scene = std::string(world) + "/" + std::string(area);
        out << "Switch Vulkan scene presented scene=" << scene << " story=" << story
            << " controller_enabled=" << enabled << " tick=" << armGetSystemTick() << std::endl;
    }
};
} // namespace

int RunPlayerHost(int argc, char **argv, RunPlayer run) {
    if (!envHasNextLoad() || R_FAILED(envSetNextLoad(qa::hub, qa::hub)) ||
        argc != 2 || !qa::ValidName(argv[1])) return 1;
    const fs::path base(qa::root);
    std::ofstream result(base / (std::string(argv[1]) + ".txt"), std::ios::app);
    if (R_FAILED(romfsInit())) { result << "FAIL romfs\n"; return 1; }
    struct Guard { ~Guard() { romfsExit(); } } guard;
    pal4::dev::InitializeErrorRecovery(argv[1],false);
    struct CloseRecovery { ~CloseRecovery() { pal4::dev::ShutdownErrorRecovery(); } } closeRecovery;
    try {
        Host host;
        host.PrepareTrial(base,argv[1]);
        const auto &trial = host.trial;
        if (trial.detail) {
            portable::Settings settings;
            settings.reduce_distant_detail_override = trial.detail == 1;
            portable::FileSettingsStore(host.saves / "pal4-port.set").Save(settings);
        }
        if (trial.culling &&
            (setenv("PAL4_VULKAN_DFF_CULL_WORKER", trial.culling == 3 ? "0" : "1", 1) ||
             setenv("PAL4_VULKAN_DFF_CULL_VERIFY", trial.culling == 2 ? "1" : "0", 1)))
            throw std::runtime_error("cannot set culling policy");
        auto args = trial.Arguments(argv[0], base);
        std::vector<char *> values;
        for (auto &s : args) values.push_back(s.data());
        result << "running slot=" << trial.slot << " seconds=" << trial.seconds
               << " mode=" << appletGetOperationMode() << " profile=" << trial.profile
               << " shadows=" << trial.shadows << " route=" << trial.route << " culling=" << trial.culling
               << " detail=" << trial.detail
               << " sweep=" << trial.sweep
               << " dwell=" << trial.arrivalDwell
               << std::endl;
        switch_game::ConfigureFrameWorkers();
        const auto code = [&] {
            portable::FrameWorker::Session frameWorkers;
            return run(static_cast<int>(values.size()), values.data(), host);
        }();
        const auto frequency = armGetSystemTickFreq();
        if (qa::activeSurvey) host.survey.Trace(result);
        if (const auto &sample = qa::clockSample; sample.firstCpu) {
            result << "timestamp reported_ns=" << sample.period << " valid_bits=" << sample.bits
                   << " gpu=" << sample.firstGpu << ',' << sample.lastGpu
                   << " host=" << sample.firstCpu << ',' << sample.lastCpu << '\n';
        }
        std::ostringstream ticks;
        const auto presented = qa::presented.Prefix();
        qa::WriteTicks(ticks,frequency,host.firstScene,presented);
        std::ofstream samples(host.logs / "present.txt");
        samples << ticks.view();
        samples.close();
        const auto end = presented.end();
        const auto warmup=host.survey.entry.Screening()?1:5;
        const auto first = std::lower_bound(presented.begin(), end, host.firstScene + warmup * frequency);
        const bool partial = trial.PartialRoute(code, host.expired);
        const bool completed = trial.CompletedRoute(code, host.scene, host.presentedStory);
        const bool timed = host.expired && host.firstScene &&
            end - first >= 2 && end[-1] >= host.firstScene + (trial.seconds - 1) * frequency;
        result << "scene_views=" << qa::sceneViews.observed << " non_native=" << qa::sceneViews.mismatches
               << " expected=1280x720 operation=" << appletGetOperationMode() << '\n';
        std::ostringstream proof;
        if (qa::activeSurvey) host.survey.Report(proof);
        const bool cameraOk = !trial.sweep || host.sweep.Verify(proof);
        result<<proof.view();
        if (!qa::sceneViews.Verified() || !cameraOk || (code && !partial) || !host.firstScene || !samples ||
            presented.size() == qa::presented.capacity || end - first < 2 || end[-1] <= *first ||
            (trial.route ? !(completed || (partial && timed)) : !timed)) {
            result << "FAIL code=" << code << " count=" << presented.size() << " scene=" << host.scene << '\n';
            return 1;
        }
        // One aggregate read per completed suite. No FAT/FTP activity on
        // behalf of surveys until the game and present worker have stopped.
        if (qa::activeSurvey) {
            std::ofstream bundle(base / "surveys" / (trial.fixture + ".ticks"),std::ios::app);
            bundle<<"begin "<<argv[1]<<' '<<presented.size()<<' '<<appletGetOperationMode()<<'\n'
                  <<proof.view()<<"ticks\n"<<ticks.view()<<"end "<<argv[1]<<'\n';
            bundle.close();
            if (!bundle) throw std::runtime_error("cannot append survey ticks");
        }
        result << (completed ? "OK completed_route story=20200 " : partial ? "SAMPLED partial_route code=5 " : "OK ") << host.scene
               << " queue_fps=" << double(end - first - 1) * frequency / (end[-1] - *first)
               << " count=" << presented.size() << '\n';
        return 0;
    } catch (const std::exception &e) {
        result << "FAIL " << e.what() << '\n';
        return 1;
    }
}
} // namespace pal4::sdl_game
